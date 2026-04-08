#include <Arduino.h>
#include "CTBot.h"
#include "token.h"
#include "DHT.h"
#include "ListLib.h"
#include "HTTPClient.h"
#include "time.h"

// Telegram bot object
CTBot telegrambot;
TBMessage msg;
List<int64_t> subscribers;

// Basic weather data for the bot
float humidity;
float temperature;

struct WeatherInfoData
{
  int64_t userId;
  String userName;
  float temperature;
  float humidity;
  String time;
};

// DHT definition
#define DHTTYPE DHT11

const int DHTPin = 32;
DHT dht(DHTPin, DHTTYPE);

// char buffers used for messages
char buffervaluetime[50];
char bufferbotmessage[100];
char bufferserialmessage[100];
char bufferapimessage[200];

// API handling
constexpr int maxapiattemps = 5;
String httpGETRequest(const char *serverName);
String httpPOSTRequest(const char *serverName, String payload);
String serializeWeatherInfoToJson(WeatherInfoData info);
void deserializeJsonToWeatherInfo(String json, std::vector<WeatherInfoData> &infoArray);

// Time handling
const char *ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 3600;
const int daylightOffset_sec = 3600;
void formatTimeInfo(struct tm timeinfo, char* buffervaluetime);

void setup()
{
  // Basic setup: serial, wifi, timer, bot
  Serial.begin(115200);

  Serial.println("Iniciando Bot de Telegram");
  telegrambot.wifiConnect(ssid, password);
  telegrambot.setTelegramToken(token);

  if (telegrambot.testConnection())
  {
    Serial.println("\n Conectado");
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  }
  else
  {
    Serial.println("Error al conectar el bot, quiza problema de conexion, quiza del token de Telegram.\nSi querias mas info haber usado manehjo de errores pisha");
  }
  dht.begin();
}

void loop()
{
  // Read current data from DHT sensor and display to serial monitor
  humidity = dht.readHumidity();
  temperature = dht.readTemperature();
  sprintf(bufferserialmessage, "Temperature: %.2fºC - Humidity: %.2f%%.", temperature, humidity);
  Serial.println(bufferserialmessage);

  if (CTBotMessageText == telegrambot.getNewMessage(msg))
  {
    // new message has been received. print message details to serial monitor
    delay(100);
    sprintf(bufferbotmessage, "From: <%s> - UserName: <%s:%s> - Message: %s", msg.sender.firstName, msg.sender.username, (String)msg.sender.id, msg.text);
    delay(100);
    Serial.println(bufferbotmessage);

    // Check if the message is a command
    if (msg.text == "/start")
    {
      telegrambot.sendMessage(msg.sender.id, welcomeMessage);
      telegrambot.sendMessage(msg.sender.id, msg.sender.firstName);

      return;
    }

    // Basic handling
    // Display the current temperature and humidity of this device
    if (msg.text == "show")
    {
      if (msg.sender.id == myUserId)
      {
        telegrambot.sendMessage(msg.sender.id, "You already know the temperature of your house, bro, but whatever");
      }
      sprintf(bufferbotmessage, "%s's room -> Temperature: %.2fºC - Humidity: %.2f%%.", ownerName.c_str(), temperature, humidity);
      telegrambot.sendMessage(msg.sender.id, bufferbotmessage);

      return;
    }

    // Subscription handling
    // List all subscribers
    if (msg.text == "subscribers")
    {
      if (subscribers.IsEmpty())
      {
        telegrambot.sendMessage(msg.sender.id, "No subscribers found");
        return;
      }

      String subscribersList = "Subscribers: ";
      for (int i = 0; i < subscribers.Count(); i++)
      {
        subscribersList += (String)subscribers[i];
        if (i < subscribers.Count() - 1)
          subscribersList += ", ";
      }
      telegrambot.sendMessage(msg.sender.id, subscribersList);

      return;
    }

    // Subscribe to the broadcast list
    if (msg.text == "subscribe")
    {
      if (!subscribers.Contains(msg.sender.id))
      {
        subscribers.Add(msg.sender.id);
        telegrambot.sendMessage(msg.sender.id, "You have been subscribed to the broadcast list");
      }
      else
      {
        telegrambot.sendMessage(msg.sender.id, "You are already subscribed to the broadcast list");
      }

      return;
    }

    // Unsubscribe from the broadcast list
    if (msg.text == "unsubscribe")
    {
      if (subscribers.Contains(msg.sender.id))
      {
        subscribers.Remove(subscribers.IndexOf(msg.sender.id));
        telegrambot.sendMessage(msg.sender.id, "You have been unsubscribed to the broadcast list");
        subscribers.Trim();
      }
      else
      {
        telegrambot.sendMessage(msg.sender.id, "You are not susbcribed to the broadcast list");
      }

      return;
    }

    // Broadcast the current temperature and humidity to all subscribers
    if (msg.text == "broadcast")
    {
      sprintf(bufferbotmessage, "%s's room -> Temperature: %.2fºC - Humidity: %.2f%%.", ownerName.c_str(), temperature, humidity);
      Serial.println(bufferbotmessage);
      if (subscribers.IsEmpty())
      {
        telegrambot.sendMessage(msg.sender.id, "No subscribers found");
      }
      else
      {
        for (int i = 0; i < subscribers.Count(); i++)
        {
          telegrambot.sendMessage(subscribers[i], bufferbotmessage);
        }
      }

      return;
    }

    // API handling
    // Store current data to the API
    if (msg.text == "api-save")
    {
      struct tm timeinfo;
      if (!getLocalTime(&timeinfo))
      {
        Serial.println("Failed to obtain time");
        return;
      }
      
      formatTimeInfo(timeinfo, buffervaluetime);
      Serial.println(buffervaluetime);

      WeatherInfoData data;
      data.userId = myUserId;
      data.userName = ownerName;
      data.temperature = temperature;
      data.humidity = humidity;
      data.time = buffervaluetime;

      String serialized = serializeWeatherInfoToJson(data);
      Serial.println(serialized);

      // Serial.println(httpPOSTRequest(apiServerUrl, serialized));
      Serial.println(httpPOSTRequest(apiServerUrl, serialized));
      
      telegrambot.sendMessage(msg.sender.id, "Data stored successfully");

      return;
    }

    // Retrieve historical data from the API
    if (msg.text == "api-historic")
    {
      // String historical = httpGETRequest(apiServerUrl);
      String historical = httpGETRequest(apiServerUrl);
      if (historical == "{}")
      {
        telegrambot.sendMessage(msg.sender.id, "No historical data found");
        return;
      }

      std::vector<WeatherInfoData> infoArray;
      deserializeJsonToWeatherInfo(historical, infoArray);
      Serial.println(infoArray.size());

      for (const WeatherInfoData &info : infoArray)
      {
        sprintf(bufferapimessage, "Historical data for %s -> Temperature: %.2fºC - Humidity: %.2f%% - Time: %s", info.userName.c_str(), info.temperature, info.humidity, info.time.c_str());
        telegrambot.sendMessage(msg.sender.id, bufferapimessage);
      }

      return;
    }

    // Retrieve the graphic of historical data from the API
    if (msg.text == "api-graphic")
    {
      String url = (String)apiServerUrl + "/graphics?clientId=" + (String)msg.sender.id + "&deviceId=" + (String)myUserId;
      String graphic = httpGETRequest(url.c_str());

      if (graphic == "{}")
      {
        telegrambot.sendMessage(msg.sender.id, "No graphic data found");
        return;
      }

      return;
    }
  }
  delay(500);
}

void formatTimeInfo(struct tm timeinfo, char* buffervaluetime)
{
  sprintf(buffervaluetime, "%s-%02d-%02dT%02d:%02d:%02d",
          String(timeinfo.tm_year + 1900).c_str(),
          timeinfo.tm_mon + 1,
          timeinfo.tm_mday,
          timeinfo.tm_hour,
          timeinfo.tm_min,
          timeinfo.tm_sec);
}

String httpGETRequest(const char *serverName)
{
  WiFiClient client;
  HTTPClient http;

  // Your Domain name with URL path or IP address with path
  http.begin(client, serverName);

  // Send HTTP GET request
  String payload = "{}";
  int apiattemps = 0;
  int httpResponseCode = -1;

  do 
  {
    httpResponseCode = http.GET();
    if (httpResponseCode > 0)
    {
      Serial.print("HTTP Response code: ");
      Serial.println(httpResponseCode);
      if (httpResponseCode == HTTP_CODE_OK)
        payload = http.getString();
    }
    else
    {
      Serial.print("Error code: ");
      Serial.println(httpResponseCode);
    }
  } while (httpResponseCode <= 0 && apiattemps < maxapiattemps);

  if (apiattemps >= maxapiattemps)
  {
    Serial.println("Max API attemps reached");
  }

  // Free resources
  http.end();

  return payload;
}

String httpPOSTRequest(const char *serverName, String payload)
{
  WiFiClient client;
  HTTPClient http;

  // Your Domain name with URL path or IP address with path
  http.begin(client, serverName);

  // Specify content-type header
  http.addHeader("Content-Type", "application/json");

  // Send HTTP POST request
  String response = "{}";
  int httpResponseCode;
  int apiattemps = 0;

  do
  {
    httpResponseCode = http.POST(payload);
    if (httpResponseCode > 0)
    {
      Serial.print("HTTP Response code: ");
      Serial.println(httpResponseCode);
      if (httpResponseCode == HTTP_CODE_OK)
        response = http.getString();
    }
    else
    {
      Serial.print("Error code: ");
      Serial.println(httpResponseCode);
    }
  } while (httpResponseCode <= 0 && apiattemps < maxapiattemps);

  if (apiattemps >= maxapiattemps)
  {
    Serial.println("Max API attemps reached");
  }

  // Free resources
  http.end();

  return response;
}

String serializeWeatherInfoToJson(WeatherInfoData info)
{
  StaticJsonDocument<256> doc; // Adjust size as needed

  doc["userId"] = info.userId;
  doc["userName"] = info.userName;
  doc["temperature"] = info.temperature;
  doc["humidity"] = info.humidity;
  doc["time"] = info.time;

  String json;
  serializeJson(doc, json);
  return json;
}

void deserializeJsonToWeatherInfo(String json, std::vector<WeatherInfoData> &infoArray)
{
  // Suponiendo que 'json' es un array de objetos JSON.
  StaticJsonDocument<1024> doc; // Ajusta el tamaño según sea necesario.

  Serial.print("Deserializando JSON: ");
  Serial.println(json);

  // Deserializar el JSON en el documento.
  DeserializationError error = deserializeJson(doc, json);
  if (error)
  {
    Serial.print(F("deserializeJson() falló con el código "));
    Serial.println(error.c_str());
    return;
  }

  // Contar cuántos objetos hay en el array JSON.
  int count = doc.size();
  Serial.print("Número de objetos en el array JSON: ");
  Serial.println(count);

  // Iterar sobre cada objeto del array JSON.
  for (int i = 0; i < count; i++)
  {
    WeatherInfoData info{
        .userId = doc[i]["userId"].as<int64_t>(),
        .userName = doc[i]["userName"],
        .temperature = doc[i]["temperature"].as<float>(),
        .humidity = doc[i]["humidity"].as<float>(),
        .time = doc[i]["time"]};

    infoArray.push_back(info);
  }

  Serial.println("Deserialización completada.");
}