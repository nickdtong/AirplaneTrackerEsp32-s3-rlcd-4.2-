#pragma once

#include <Arduino.h>
#include <WebServer.h>
#include <ESPmDNS.h>

class WebDashboard {
public:
  void begin();
  void end();
  void handleClient();
  String getHostname();

  String currentModeName = "Nearby";
  volatile bool refreshRequested = false;
  volatile bool settingsChanged  = false;  // Poll interval/radius/address changed
  volatile bool locationChanged  = false;  // Address was geocoded to new coordinates

private:
  WebServer* server = nullptr;
  String hostname;
  String sessionToken;

  void resolveHostname();
  void setupRoutes();
  bool checkAuth();

  // Route handlers
  void handleDashboard();
  void handleLogin();
  void handleGetConfig();
  void handleSetConfig();
  void handleGetAircraft();
  void handleGetTracked();
  void handleSetTracked();
  void handleRefresh();
  void handleReset();
  void handleNotFound();
};

extern WebDashboard gDashboard;
