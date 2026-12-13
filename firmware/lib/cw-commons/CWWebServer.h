#pragma once

#include <WiFi.h>
#include <CWPreferences.h>
#include "CWReload.h"
#include "StatusController.h"
#include "SettingsWebPage.h"

#ifndef CLOCKFACE_NAME
  #define CLOCKFACE_NAME "UNKNOWN"
#endif

WiFiServer server(80);

struct ClockwiseWebServer
{
  String httpBuffer;
  bool force_restart;
  const char* HEADER_TEMPLATE_D = "X-%s: %d\r\n";
  const char* HEADER_TEMPLATE_S = "X-%s: %s\r\n";
 
  static ClockwiseWebServer *getInstance()
  {
    static ClockwiseWebServer base;
    return &base;
  }

  void startWebServer()
  {
    server.begin();
    StatusController::getInstance()->blink_led(100, 3);
  }

  void stopWebServer()
  {
    server.stop();
  }

  void handleHttpRequest()
  {
    if (force_restart)
      StatusController::getInstance()->forceRestart();


    WiFiClient client = server.available();
    if (client)
    {
      StatusController::getInstance()->blink_led(100, 1);

      while (client.connected())
      {
        if (client.available())
        {
          char c = client.read();
          httpBuffer.concat(c);

          if (c == '\n')
          {
            uint8_t method_pos = httpBuffer.indexOf(' ');
            uint8_t path_pos = httpBuffer.indexOf(' ', method_pos + 1);

            String method = httpBuffer.substring(0, method_pos);
            String path = httpBuffer.substring(method_pos + 1, path_pos);
            String key = "";
            String value = "";

            if (path.indexOf('?') > 0)
            {
              key = path.substring(path.indexOf('?') + 1, path.indexOf('='));
              value = path.substring(path.indexOf('=') + 1);
              path = path.substring(0, path.indexOf('?'));
            }

            processRequest(client, method, path, key, value);
            httpBuffer = "";
            break;
          }
        }
      }
      delay(1);
      client.stop();
    }
  }

  void processRequest(WiFiClient client, String method, String path, String key, String value)
  {
    if (method == "GET" && path == "/") {
      client.println("HTTP/1.0 200 OK");
      client.println("Content-Type: text/html");
      client.println();
      client.println(SETTINGS_PAGE);
    } else if (method == "GET" && path == "/get") {
      getCurrentSettings(client);
    } else if (method == "GET" && path == "/read") {
      if (key == "pin") {
        readPin(client, key, value.toInt());
      }
    } else if (method == "POST" && path == "/restart") {
      client.println("HTTP/1.0 204 No Content");
      force_restart = true;
    } else if (method == "POST" && path == "/reload") {
      // Re-fetch and rebuild the current theme in place, no reboot.
      cwReloadRequested() = true;
      client.println("HTTP/1.0 204 No Content");
    } else if (method == "POST" && path == "/set") {
      ClockwiseParams::getInstance()->load();
      //a baby seal has died due this ifs
      if (key == ClockwiseParams::getInstance()->PREF_DISPLAY_BRIGHT) {
        ClockwiseParams::getInstance()->displayBright = value.toInt();
      } else if (key == ClockwiseParams::getInstance()->PREF_WIFI_SSID) {
        ClockwiseParams::getInstance()->wifiSsid = value;
      } else if (key == ClockwiseParams::getInstance()->PREF_WIFI_PASSWORD) {
        ClockwiseParams::getInstance()->wifiPwd = value;
      } else if (key == "autoBright") {   //autoBright=0010,0800
        ClockwiseParams::getInstance()->autoBrightMin = value.substring(0,4).toInt();
        ClockwiseParams::getInstance()->autoBrightMax = value.substring(5,9).toInt();
      } else if (key == ClockwiseParams::getInstance()->PREF_SWAP_BLUE_GREEN) {
        ClockwiseParams::getInstance()->swapBlueGreen = (value == "1");
      } else if (key == ClockwiseParams::getInstance()->PREF_SWAP_BLUE_RED) {
        ClockwiseParams::getInstance()->swapBlueRed = (value == "1");
      } else if (key == ClockwiseParams::getInstance()->PREF_USE_24H_FORMAT) {
        ClockwiseParams::getInstance()->use24hFormat = (value == "1");
      } else if (key == ClockwiseParams::getInstance()->PREF_LDR_PIN) {
        ClockwiseParams::getInstance()->ldrPin = value.toInt();
      } else if (key == ClockwiseParams::getInstance()->PREF_TIME_ZONE) {
        ClockwiseParams::getInstance()->timeZone = value;
      } else if (key == ClockwiseParams::getInstance()->PREF_NTP_SERVER) {
        ClockwiseParams::getInstance()->ntpServer = value;
      } else if (key == ClockwiseParams::getInstance()->PREF_CANVAS_FILE) {
        ClockwiseParams::getInstance()->canvasFile = value;
        cwReloadRequested() = true;        // no reboot needed for a new face
      } else if (key == ClockwiseParams::getInstance()->PREF_CANVAS_SERVER) {
        ClockwiseParams::getInstance()->canvasServer = value;
        cwReloadRequested() = true;
      } else if (key == ClockwiseParams::getInstance()->PREF_MANUAL_POSIX) {
        ClockwiseParams::getInstance()->manualPosix = value;
      } else if (key == ClockwiseParams::getInstance()->PREF_DISPLAY_ROTATION) {
        ClockwiseParams::getInstance()->displayRotation = value.toInt();
      } else if (key == ClockwiseParams::getInstance()->PREF_DRIVER) {
        ClockwiseParams::getInstance()->driver = value.toInt();
      }  else if (key == ClockwiseParams::getInstance()->PREF_I2CSPEED) {
        ClockwiseParams::getInstance()->i2cSpeed = value.toInt();
      }  else if (key == ClockwiseParams::getInstance()->PREF_E_PIN) {
        ClockwiseParams::getInstance()->E_pin = value.toInt();
      }  else if (key == ClockwiseParams::getInstance()->PREF_WEATHER_LAT) {
        ClockwiseParams::getInstance()->weatherLat = value;
      }  else if (key == ClockwiseParams::getInstance()->PREF_WEATHER_LON) {
        ClockwiseParams::getInstance()->weatherLon = value;
      }  else if (key == ClockwiseParams::getInstance()->PREF_NIGHT_FILE) {
        ClockwiseParams::getInstance()->nightFile = value;
        cwReloadRequested() = true;        // re-evaluate which face applies now
      }  else if (key == ClockwiseParams::getInstance()->PREF_NIGHT_MODE) {
        ClockwiseParams::getInstance()->nightMode = value.toInt();
        cwReloadRequested() = true;
      }  else if (key == ClockwiseParams::getInstance()->PREF_NIGHT_START) {
        ClockwiseParams::getInstance()->nightStart = value.toInt();
        cwReloadRequested() = true;
      }  else if (key == ClockwiseParams::getInstance()->PREF_NIGHT_END) {
        ClockwiseParams::getInstance()->nightEnd = value.toInt();
        cwReloadRequested() = true;
      }
      ClockwiseParams::getInstance()->save();
      client.println("HTTP/1.0 204 No Content");
    } else if (method == "POST" && path == "/locate") {
      // Weather card: resolve the network's location with ip-api.com and store
      // it, so themes can ask for the weather without knowing coordinates.
      String lat, lon, city;
      bool ok = locateByIp(lat, lon, city);

      ClockwiseParams::getInstance()->load();
      if (ok) {
        ClockwiseParams::getInstance()->weatherLat = lat;
        ClockwiseParams::getInstance()->weatherLon = lon;
        ClockwiseParams::getInstance()->save();
      }

      client.println("HTTP/1.0 204 No Content");
      client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_WEATHER_LAT, lat.c_str());
      client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_WEATHER_LON, lon.c_str());
      client.printf(HEADER_TEMPLATE_S, "weatherCity", city.c_str());
      client.printf(HEADER_TEMPLATE_D, "weatherLocated", ok ? 1 : 0);
      client.println();
    }
  }

  // Reads `"key":123.45` from a JSON body.
  String jsonNumber(const String &body, const char *key) {
    int i = body.indexOf(key);
    if (i < 0) return String();
    i = body.indexOf(':', i + strlen(key));
    if (i < 0) return String();
    int j = i + 1;
    while (j < (int)body.length() && (body[j] == ' ' || body[j] == '"')) j++;
    int start = j;
    while (j < (int)body.length() &&
           (isdigit(body[j]) || body[j] == '.' || body[j] == '-' || body[j] == '+')) j++;
    return body.substring(start, j);
  }

  // Reads `"key":"text"` from a JSON body.
  String jsonString(const String &body, const char *key) {
    int i = body.indexOf(key);
    if (i < 0) return String();
    int a = body.indexOf('"', body.indexOf(':', i + strlen(key)) + 1);
    if (a < 0) return String();
    int b = body.indexOf('"', a + 1);
    if (b < 0) return String();
    return body.substring(a + 1, b);
  }

  // ip-api.com over plain HTTP (the free endpoint has no TLS), ~1 s.
  bool locateByIp(String &lat, String &lon, String &city) {
    WiFiClient net;
    if (!net.connect("ip-api.com", 80)) {
      Serial.println("[Weather] ip-api.com unreachable");
      return false;
    }
    net.print("GET /json/?fields=status,lat,lon,city HTTP/1.1\r\n");
    net.print("Host: ip-api.com\r\n");
    net.print("Connection: close\r\n\r\n");

    String body;
    unsigned long start = millis();
    while (millis() - start < 4000) {
      while (net.available()) body += (char)net.read();
      if (!net.connected() && !net.available()) break;
    }
    net.stop();

    int p = body.indexOf("\r\n\r\n");
    if (p >= 0) body = body.substring(p + 4);
    if (body.indexOf("\"status\":\"success\"") < 0) {
      Serial.println("[Weather] ip-api lookup failed");
      return false;
    }
    lat = jsonNumber(body, "\"lat\"");
    lon = jsonNumber(body, "\"lon\"");
    city = jsonString(body, "\"city\"");
    Serial.printf("[Weather] located at %s,%s (%s)\n", lat.c_str(), lon.c_str(), city.c_str());
    return lat.length() > 0 && lon.length() > 0;
  }



  void readPin(WiFiClient client, String key, uint16_t pin) {
    ClockwiseParams::getInstance()->load();

    client.println("HTTP/1.0 204 No Content");
    client.printf(HEADER_TEMPLATE_D, key, analogRead(pin));
    
    client.println();
  }


  void getCurrentSettings(WiFiClient client) {
    ClockwiseParams::getInstance()->load();

    client.println("HTTP/1.0 204 No Content");

    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_DISPLAY_BRIGHT, ClockwiseParams::getInstance()->displayBright);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_DISPLAY_ABC_MIN, ClockwiseParams::getInstance()->autoBrightMin);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_DISPLAY_ABC_MAX, ClockwiseParams::getInstance()->autoBrightMax);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_SWAP_BLUE_GREEN, ClockwiseParams::getInstance()->swapBlueGreen);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_SWAP_BLUE_RED, ClockwiseParams::getInstance()->swapBlueRed);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_USE_24H_FORMAT, ClockwiseParams::getInstance()->use24hFormat);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_LDR_PIN, ClockwiseParams::getInstance()->ldrPin);    
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_TIME_ZONE, ClockwiseParams::getInstance()->timeZone.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_WIFI_SSID, ClockwiseParams::getInstance()->wifiSsid.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_NTP_SERVER, ClockwiseParams::getInstance()->ntpServer.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_CANVAS_FILE, ClockwiseParams::getInstance()->canvasFile.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_CANVAS_SERVER, ClockwiseParams::getInstance()->canvasServer.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_MANUAL_POSIX, ClockwiseParams::getInstance()->manualPosix.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_WEATHER_LAT, ClockwiseParams::getInstance()->weatherLat.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_WEATHER_LON, ClockwiseParams::getInstance()->weatherLon.c_str());
    client.printf(HEADER_TEMPLATE_S, ClockwiseParams::getInstance()->PREF_NIGHT_FILE, ClockwiseParams::getInstance()->nightFile.c_str());
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_NIGHT_MODE, ClockwiseParams::getInstance()->nightMode);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_NIGHT_START, ClockwiseParams::getInstance()->nightStart);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_NIGHT_END, ClockwiseParams::getInstance()->nightEnd);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_DISPLAY_ROTATION, ClockwiseParams::getInstance()->displayRotation);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_DRIVER, ClockwiseParams::getInstance()->driver);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_I2CSPEED, ClockwiseParams::getInstance()->i2cSpeed);
    client.printf(HEADER_TEMPLATE_D, ClockwiseParams::getInstance()->PREF_E_PIN, ClockwiseParams::getInstance()->E_pin);

    client.printf(HEADER_TEMPLATE_S, "CW_FW_VERSION", CW_FW_VERSION);
    client.printf(HEADER_TEMPLATE_S, "CW_FW_NAME", CW_FW_NAME);
    client.printf(HEADER_TEMPLATE_S, "CLOCKFACE_NAME", CLOCKFACE_NAME);
    client.println();
  }
  
};
