#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <CWPreferences.h>
#include <CWHttpClient.h>

// Generic weather / temperature / location provider.
//
// Acquisition lives here in cw-commons so any clockface can consume it: the
// face reads code(), tempC(), isDay() and draws what its theme asks for. The
// settings page asks for locate() and stores the result in NVS like any other
// setting. Nothing here knows about icons, themes or a single face.
//
// One Open-Meteo fetch per 30 minutes serves code, temperature and is_day;
// the fetch happens from update() so a reload never opens two TLS sessions.
class CWWeather
{
public:
  static CWWeather *getInstance()
  {
    static CWWeather base;
    return &base;
  }

  static const uint32_t REFRESH_MS = 30UL * 60UL * 1000UL;
  static const uint32_t RETRY_MS   = 5UL * 60UL * 1000UL;   // after a failure

  // Call once per loop tick from the clockface: refreshes when due or stale.
  // A failed attempt backs off for RETRY_MS instead of retrying every tick.
  void update()
  {
    bool due = _due || _fetchedAt == 0 || (millis() - _fetchedAt) >= _nextDelayMs;
    if (due)
    {
      bool ok = refresh();
      _due = false;
      _fetchedAt = millis();
      _nextDelayMs = ok ? REFRESH_MS : RETRY_MS;
    }
  }

  // A theme change or a night-mode setting may need values before the next
  // interval; update() picks this up on the following tick, never in setup().
  void markDue() { _due = true; }

  int  code()     const { return _code; }        // WMO code, -1 = unknown
  int  tempC()    const { return _tempC; }       // rounded degC, -128 = unknown
  int  tempF()    const { return _tempC == -128 ? -128 : (int)(_tempC * 9 / 5 + 32); }
  bool isDay()    const { return _isDay; }
  bool sunKnown() const { return _sunKnown; }    // is_day seen at least once
  uint32_t generation() const { return _generation; }   // bumps on each success

  double lastLat() const { return _lastLat; }
  double lastLon() const { return _lastLon; }
  String lastCity() const { return _lastCity; }

  // ip-api.com on the device (plain HTTP, ~1 s); stores lat/lon in NVS.
  bool locate()
  {
    WiFiClient net;
    if (!net.connect("ip-api.com", 80))
    {
      Serial.println("[Weather] ip-api.com unreachable");
      return false;
    }
    net.print("GET /json/?fields=status,lat,lon,city HTTP/1.1\r\n");
    net.print("Host: ip-api.com\r\n");
    net.print("Connection: close\r\n\r\n");

    // Fixed buffer: no per-char String churn (AGENTS.md §6.3).
    static char buf[512];
    int n = 0;
    unsigned long start = millis();
    while (millis() - start < 4000 && n < (int)sizeof(buf) - 1)
    {
      while (net.available() && n < (int)sizeof(buf) - 1)
        buf[n++] = (char)net.read();
      if (!net.connected() && !net.available()) break;
    }
    buf[n] = '\0';
    net.stop();

    char *json = strstr(buf, "\r\n\r\n");         // plain HTTP: drop headers
    json = dechunkInPlace(json ? json + 4 : buf);

    DynamicJsonDocument doc(512);
    if (deserializeJson(doc, json) ||
        strcmp(doc["status"] | "", "success") != 0)
    {
      Serial.println("[Weather] ip-api lookup failed");
      return false;
    }

    _lastLat = doc["lat"].as<double>();
    _lastLon = doc["lon"].as<double>();
    _lastCity = doc["city"] | "";

    ClockwiseParams::getInstance()->load();
    ClockwiseParams::getInstance()->weatherLat = String(_lastLat, 4);
    ClockwiseParams::getInstance()->weatherLon = String(_lastLon, 4);
    ClockwiseParams::getInstance()->save();

    Serial.printf("[Weather] located at %.4f,%.4f (%s)\n",
                  _lastLat, _lastLon, _lastCity.c_str());
    return true;
  }

  // What the WMO code means, independent of how a face draws it. The order
  // matches the canvas face's icon table and sprite keys (sun..fog).
  enum WeatherCondition
  {
    COND_CLEAR_DAY = 0,
    COND_CLEAR_NIGHT,
    COND_CLOUD,
    COND_RAIN,
    COND_STORM,
    COND_SNOW,
    COND_FOG
  };

  // Partly cloudy (2) and overcast (3) share COND_CLOUD: three near-identical
  // grey clouds are not distinguishable on an 8x8 tile at arm's length.
  static WeatherCondition condition(int code, bool isDay)
  {
    if (code == 0 || code == 1)
      return isDay ? COND_CLEAR_DAY : COND_CLEAR_NIGHT;
    if (code == 45 || code == 48)
      return COND_FOG;
    if (code >= 95)
      return COND_STORM;                                    // thunderstorm, before snow
    if ((code >= 71 && code <= 77) || code == 85 || code == 86)
      return COND_SNOW;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82))
      return COND_RAIN;
    return COND_CLOUD;
  }

  // Condition names for text displays, <= 5 characters (the longest the canvas
  // text budget allows); CLOUD is the longest name by design.
  static const char *name(WeatherCondition c)
  {
    switch (c)
    {
    case COND_CLEAR_DAY: return "SUN";      // 3
    case COND_CLEAR_NIGHT: return "MOON";   // 4
    case COND_RAIN: return "RAIN";          // 4
    case COND_STORM: return "STORM";        // 5
    case COND_SNOW: return "SNOW";          // 4
    case COND_FOG: return "FOG";            // 3
    default: return "CLOUD";                // 5
    }
  }

  // Day or night for faces that need it: the provider's is_day once known, the
  // local hour (0-23) as a stand-in before the first fetch.
  bool dayNow(int hour24) const
  {
    if (_sunKnown)
      return _isDay;
    return (hour24 >= 6 && hour24 < 19);
  }

private:
  // Open-Meteo answers with Transfer-Encoding: chunked, so the raw stream
  // carries hex chunk sizes and CRLF framing that is not JSON. Peel it off
  // in place (write cursor never passes the read cursor); a plain body whose
  // first byte is not hex passes through untouched. Fixed buffers only, no
  // String churn (AGENTS.md §6.3).
  static char *dechunkInPlace(char *buf)
  {
    char c = buf[0];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
      return buf;

    char *w = buf;                                // write cursor
    char *r = buf;
    while (*r)
    {
      char *nl = strstr(r, "\r\n");
      if (!nl)
        break;
      *nl = '\0';
      long chunk = strtol(r, nullptr, 16);
      *nl = '\r';
      if (chunk <= 0)
        break;                                    // terminating 0-chunk
      char *data = nl + 2;
      memmove(w, data, (size_t)chunk);
      w += chunk;
      r = data + chunk + 2;                       // skip the CRLF after it
    }
    *w = '\0';
    return buf;
  }

  bool refresh()
  {
    ClockwiseParams::getInstance()->load();
    String lat = ClockwiseParams::getInstance()->weatherLat;
    String lon = ClockwiseParams::getInstance()->weatherLon;

    if (lat.isEmpty() || lon.isEmpty())
    {
      Serial.println("[Weather] no location - set it in the settings page");
      return false;
    }

    String tz = ClockwiseParams::getInstance()->timeZone;
    tz.replace("/", "%2F");

    String path = String("/v1/forecast?latitude=") + lat + "&longitude=" + lon +
                  "&current=weather_code,temperature_2m,is_day&timezone=" + tz;

    WiFiClientSecure net;
    ClockwiseHttpClient::getInstance()->httpGet(&net, "api.open-meteo.com",
                                                path.c_str(), 443);

    // Fixed buffer: no per-char String churn (AGENTS.md §6.3).
    static char buf[1024];
    int n = 0;
    unsigned long start = millis();
    while (millis() - start < 6000 && n < (int)sizeof(buf) - 1)
    {
      while (net.available() && n < (int)sizeof(buf) - 1)
        buf[n++] = (char)net.read();
      if (!net.connected() && !net.available()) break;
    }
    buf[n] = '\0';
    net.stop();

    char *json = dechunkInPlace(buf);   // chunked transfer encoding

    // Addressed by name: "current_units" repeats the same keys with string
    // values, so string matching on the raw text could read those instead.
    DynamicJsonDocument doc(2048);
    if (deserializeJson(doc, json))
    {
      Serial.println("[Weather] response is not JSON");
      return false;
    }

    JsonVariantConst current = doc["current"];
    if (current.isNull() || current["weather_code"].isNull())
    {
      Serial.println("[Weather] weather_code missing in the response");
      return false;
    }

    _code = current["weather_code"].as<int>();
    if (!current["is_day"].isNull())
    {
      _isDay = current["is_day"].as<int>() != 0;
      _sunKnown = true;
    }
    _tempC = current["temperature_2m"].isNull()
                 ? -128
                 : (int8_t)roundf(current["temperature_2m"].as<float>());

    _generation++;   // update() stamps the attempt time, success or failure

    Serial.printf("[Weather] code %d, %d C, %s\n",
                  _code, _tempC, _isDay ? "day" : "night");
    return true;
  }

  int  _code = -1;
  int  _tempC = -128;
  bool _isDay = true;
  bool _sunKnown = false;
  unsigned long _fetchedAt = 0;
  uint32_t _nextDelayMs = REFRESH_MS;   // REFRESH_MS on success, RETRY_MS after a failure
  bool _due = false;
  uint32_t _generation = 0;

  double _lastLat = 0;
  double _lastLon = 0;
  String _lastCity;
};