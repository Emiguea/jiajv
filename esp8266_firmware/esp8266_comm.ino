/*
 * 智能家居安防系统 - ESP8266 WiFi通信模块
 * 功能: 接收STM32数据，通过WiFi推送到Flask后端
 */

#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ArduinoJson.h>
#include <SoftwareSerial.h>

/* WiFi配置 */
const char* ssid = "your_wifi_ssid";        /* 请修改为实际WiFi名称 */
const char* password = "your_wifi_password"; /* 请修改为实际WiFi密码 */

/* Flask后端配置 */
const char* serverHost = "192.168.1.100";   /* Flask服务器IP */
const uint16_t serverPort = 5000;            /* Flask服务器端口 */

/* UART配置 (与STM32通信) */
#define STM32_RX D2  /* ESP8266 RX 连接 STM32 TX (PA9) */
#define STM32_TX D3  /* ESP8266 TX 连接 STM32 RX (PA10) */
#define BAUD_RATE 115200

/* 软件串口用于与STM32通信 */
SoftwareSerial stm32Serial(STM32_RX, STM32_TX);

/* WiFi客户端 */
WiFiClient wifiClient;

/* 状态变量 */
bool wifiConnected = false;
unsigned long lastReconnectAttempt = 0;
const unsigned long RECONNECT_INTERVAL = 5000; /* 重连间隔 (ms) */

/* 缓冲区大小 */
const int JSON_BUFFER_SIZE = 512;
const int RX_BUFFER_SIZE = 256;
char rxBuffer[RX_BUFFER_SIZE];
int rxBufferIndex = 0;

/* 函数声明 */
void connectWiFi();
void processSTM32Data();
bool sendToServer(const char* endpoint, const char* jsonData);
void handleHeartbeat(JsonObject& root);
void handleSensorData(JsonObject& root);
void handleAlarmEvent(JsonObject& root);

void setup() {
    /* 初始化串口调试 */
    Serial.begin(115200);
    delay(10);

    /* 初始化与STM32通信的串口 */
    stm32Serial.begin(BAUD_RATE);
    
    /* 初始化WiFi */
    Serial.println();
    Serial.println("ESP8266 WiFi Communication Module");
    Serial.println("==================================");
    Serial.print("Connecting to WiFi: ");
    Serial.println(ssid);
    
    connectWiFi();
}

void loop() {
    /* 检查WiFi连接状态 */
    if (!WiFi.isConnected()) {
        wifiConnected = false;
        unsigned long now = millis();
        if (now - lastReconnectAttempt > RECONNECT_INTERVAL) {
            lastReconnectAttempt = now;
            Serial.println("WiFi disconnected. Reconnecting...");
            connectWiFi();
        }
    } else {
        if (!wifiConnected) {
            wifiConnected = true;
            Serial.println("WiFi connected successfully!");
            Serial.print("IP Address: ");
            Serial.println(WiFi.localIP());
        }
    }

    /* 处理来自STM32的数据 */
    processSTM32Data();

    /* 给其他任务一些时间 */
    delay(10);
}

/* 连接WiFi */
void connectWiFi() {
    WiFi.begin(ssid, password);
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(500);
        Serial.print(".");
        attempts++;
    }
    
    Serial.println();
    
    if (WiFi.status() == WL_CONNECTED) {
        wifiConnected = true;
        Serial.println("WiFi connected!");
        Serial.print("IP: ");
        Serial.println(WiFi.localIP());
    } else {
        Serial.println("WiFi connection failed. Will retry...");
    }
}

/* 处理来自STM32的数据 */
void processSTM32Data() {
    while (stm32Serial.available()) {
        char c = stm32Serial.read();
        
        /* 检查换行符 (数据结束标志) */
        if (c == '\n' || c == '\r') {
            if (rxBufferIndex > 0) {
                rxBuffer[rxBufferIndex] = '\0';
                
                /* 解析JSON数据 */
                DynamicJsonDocument doc(JSON_BUFFER_SIZE);
                DeserializationError error = deserializeJson(doc, rxBuffer);
                
                if (!error) {
                    const char* type = doc["type"];
                    
                    if (type) {
                        if (strcmp(type, "heartbeat") == 0) {
                            handleHeartbeat(doc.as<JsonObject>());
                        } else if (strcmp(type, "data") == 0) {
                            handleSensorData(doc.as<JsonObject>());
                        } else if (strcmp(type, "alarm") == 0 || strcmp(type, "event") == 0) {
                            handleAlarmEvent(doc.as<JsonObject>());
                        }
                    }
                } else {
                    Serial.print("JSON parse error: ");
                    Serial.println(error.c_str());
                }
                
                /* 重置缓冲区 */
                rxBufferIndex = 0;
                memset(rxBuffer, 0, RX_BUFFER_SIZE);
            }
        } else {
            /* 添加到缓冲区 */
            if (rxBufferIndex < RX_BUFFER_SIZE - 1) {
                rxBuffer[rxBufferIndex++] = c;
            }
        }
    }
}

/* 处理心跳包 */
void handleHeartbeat(JsonObject& root) {
    int status = root["status"];
    int alarm = root["alarm"];
    
    Serial.print("Heartbeat - Status: ");
    Serial.print(status);
    Serial.print(", Alarm: ");
    Serial.println(alarm);
    
    /* 发送心跳到服务器 */
    DynamicJsonDocument doc(JSON_BUFFER_SIZE);
    doc["type"] = "heartbeat";
    doc["status"] = status;
    doc["alarm"] = alarm;
    doc["timestamp"] = millis();
    doc["device_id"] = "esp8266_001";
    
    char jsonBuffer[JSON_BUFFER_SIZE];
    serializeJson(doc, jsonBuffer);
    
    sendToServer("/api/heartbeat", jsonBuffer);
}

/* 处理传感器数据 */
void handleSensorData(JsonObject& root) {
    const char* sensor = root["sensor"];
    int value = root["value"];
    unsigned long timestamp = root["timestamp"];
    int alarmTriggered = root["alarmTriggered"];
    
    Serial.print("Sensor Data - ");
    Serial.print(sensor);
    Serial.print(": ");
    Serial.print(value);
    Serial.print(", Alarm: ");
    Serial.println(alarmTriggered);
    
    /* 发送传感器数据到服务器 */
    DynamicJsonDocument doc(JSON_BUFFER_SIZE);
    doc["type"] = "sensor_data";
    doc["sensor"] = sensor;
    doc["value"] = value;
    doc["timestamp"] = timestamp;
    doc["alarm_triggered"] = alarmTriggered;
    doc["device_id"] = "stm32f103_001";
    
    char jsonBuffer[JSON_BUFFER_SIZE];
    serializeJson(doc, jsonBuffer);
    
    sendToServer("/api/sensor", jsonBuffer);
}

/* 处理报警事件 */
void handleAlarmEvent(JsonObject& root) {
    const char* alarmType = root["alarm"];
    const char* message = root["message"];
    unsigned long timestamp = root["timestamp"];
    
    Serial.print("ALARM EVENT - ");
    Serial.print(alarmType);
    Serial.print(": ");
    Serial.println(message);
    
    /* 发送报警事件到服务器 */
    DynamicJsonDocument doc(JSON_BUFFER_SIZE);
    doc["type"] = "alarm";
    doc["alarm_type"] = alarmType;
    doc["message"] = message;
    doc["timestamp"] = timestamp;
    doc["device_id"] = "stm32f103_001";
    
    char jsonBuffer[JSON_BUFFER_SIZE];
    serializeJson(doc, jsonBuffer);
    
    /* 立即发送报警，确保及时通知 */
    for (int i = 0; i < 3; i++) {
        if (sendToServer("/api/alarm", jsonBuffer)) {
            Serial.println("Alarm sent successfully!");
            break;
        }
        delay(500);
    }
}

/* 发送数据到Flask服务器 */
bool sendToServer(const char* endpoint, const char* jsonData) {
    if (!wifiConnected) {
        Serial.println("Cannot send data: WiFi not connected");
        return false;
    }
    
    Serial.print("Sending to ");
    Serial.print(serverHost);
    Serial.print(endpoint);
    Serial.print(": ");
    Serial.println(jsonData);
    
    /* 连接到服务器 */
    if (!wifiClient.connect(serverHost, serverPort)) {
        Serial.println("Connection to server failed");
        return false;
    }
    
    /* 构建HTTP POST请求 */
    String request = "POST ";
    request += endpoint;
    request += " HTTP/1.1\r\n";
    request += "Host: ";
    request += serverHost;
    request += ":";
    request += String(serverPort);
    request += "\r\n";
    request += "Content-Type: application/json\r\n";
    request += "Content-Length: ";
    request += String(strlen(jsonData));
    request += "\r\n";
    request += "Connection: close\r\n";
    request += "\r\n";
    request += jsonData;
    request += "\r\n";
    
    /* 发送请求 */
    wifiClient.print(request);
    
    /* 等待响应 */
    unsigned long timeout = millis();
    while (wifiClient.connected() && !wifiClient.available()) {
        if (millis() - timeout > 5000) {
            Serial.println("Server response timeout");
            wifiClient.stop();
            return false;
        }
        delay(10);
    }
    
    /* 读取响应 */
    bool success = false;
    while (wifiClient.available()) {
        String line = wifiClient.readStringUntil('\n');
        if (line.indexOf("200") != -1 || line.indexOf("201") != -1) {
            success = true;
        }
        Serial.println(line);
    }
    
    /* 关闭连接 */
    wifiClient.stop();
    
    return success;
}
