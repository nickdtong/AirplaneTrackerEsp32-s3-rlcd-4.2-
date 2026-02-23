#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <WebServer.h>

// WiFi portal states
enum PortalState {
  PORTAL_IDLE,
  PORTAL_AP_ACTIVE,       // AP running, waiting for user
  PORTAL_CONNECTING,      // Attempting WiFi connection
  PORTAL_CONNECTED,       // Successfully connected to WiFi
  PORTAL_FAILED           // Connection failed
};

class WiFiPortal {
public:
  void startAP();
  void stopAP();
  void handleClient();    // Call in loop()
  bool connectToWiFi(const String& ssid, const String& pass, int timeoutSec = 15);
  bool isConnected();

  PortalState getState() { return state; }
  String getAPName()     { return apName; }
  String getLocalIP();
  String getConnectedSSID();

  // Callback when WiFi credentials are submitted
  typedef void (*OnCredentialsCallback)(const String& ssid, const String& pass, const String& address);
  void onCredentials(OnCredentialsCallback cb) { credsCb = cb; }

private:
  void setupRoutes();
  void handleRoot();
  void handleScan();
  void handleConnect();
  void handleStatus();
  void handleNotFound();
  String scanNetworksJSON();

  DNSServer*  dnsServer  = nullptr;
  WebServer*  webServer  = nullptr;
  PortalState state      = PORTAL_IDLE;
  String      apName;
  OnCredentialsCallback credsCb = nullptr;
};

extern WiFiPortal gPortal;
