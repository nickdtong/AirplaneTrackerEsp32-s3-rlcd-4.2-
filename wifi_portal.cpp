#include "wifi_portal.h"
#include "config_store.h"
#include <ArduinoJson.h>

WiFiPortal gPortal;

// ============================================================
// Captive Portal HTML Page
// ============================================================
static const char PORTAL_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Airplane Tracker Setup</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:-apple-system,sans-serif;background:#0a0a0a;color:#e0e0e0;padding:16px;max-width:440px;margin:0 auto}
h1{font-size:20px;text-align:center;margin:16px 0 4px;color:#fff}
.sub{text-align:center;font-size:13px;color:#888;margin-bottom:20px}
.card{background:#1a1a1a;border:1px solid #333;border-radius:12px;padding:16px;margin-bottom:16px}
.card h2{font-size:15px;color:#aaa;margin-bottom:12px;text-transform:uppercase;letter-spacing:1px}
.net{display:flex;align-items:center;padding:12px;margin:4px 0;border-radius:8px;cursor:pointer;border:2px solid transparent;transition:all .2s}
.net:hover,.net.sel{background:#222;border-color:#4a9eff}
.net .name{flex:1;font-size:15px}
.net .rssi{font-size:12px;color:#888;margin-left:8px}
.bars{display:flex;align-items:flex-end;gap:2px;height:16px;margin-left:8px}
.bars span{width:4px;background:#444;border-radius:1px}
.bars span.on{background:#4a9eff}
.bars span:nth-child(1){height:4px}
.bars span:nth-child(2){height:8px}
.bars span:nth-child(3){height:12px}
.bars span:nth-child(4){height:16px}
.lock{margin-left:6px;font-size:12px}
label{display:block;font-size:13px;color:#aaa;margin:12px 0 4px}
input[type=text],input[type=password]{width:100%;padding:10px 12px;background:#111;border:1px solid #333;border-radius:8px;color:#fff;font-size:15px;outline:none}
input:focus{border-color:#4a9eff}
.opt{font-size:11px;color:#666;margin-top:2px}
button{width:100%;padding:14px;background:#4a9eff;color:#fff;border:none;border-radius:10px;font-size:16px;font-weight:600;cursor:pointer;margin-top:16px;transition:background .2s}
button:hover{background:#3a8eef}
button:disabled{background:#333;color:#666;cursor:not-allowed}
.status{text-align:center;padding:20px;font-size:15px}
.status.ok{color:#4caf50}
.status.err{color:#f44}
.spinner{display:inline-block;width:20px;height:20px;border:3px solid #333;border-top:3px solid #4a9eff;border-radius:50%;animation:spin 1s linear infinite;margin-right:8px;vertical-align:middle}
@keyframes spin{to{transform:rotate(360deg)}}
.plane{text-align:center;font-size:32px;margin:12px 0}
.scan-btn{background:none;border:1px solid #333;color:#888;padding:8px;width:auto;margin:8px auto 0;display:block;border-radius:6px;font-size:12px}
</style>
</head>
<body>
<div class="plane">&#9992;</div>
<h1>Airplane Tracker</h1>
<p class="sub">WiFi Setup</p>

<div class="card" id="netCard">
  <h2>Available Networks</h2>
  <div id="nets"><div class="status"><div class="spinner"></div>Scanning...</div></div>
  <button class="scan-btn" onclick="scan()">&#8635; Rescan</button>
</div>

<div class="card">
  <h2>Connection</h2>
  <div id="selInfo" style="display:none">
    <label>Selected Network</label>
    <div id="selName" style="padding:8px 0;font-size:15px;color:#4a9eff"></div>
  </div>
  <label>Password</label>
  <input type="password" id="pass" placeholder="WiFi password">
  <label>Address <span style="color:#666">(optional)</span></label>
  <input type="text" id="addr" placeholder="e.g. 123 Main St, City, State">
  <p class="opt">If empty, location will be auto-detected from IP</p>
  <button id="btn" onclick="connect()" disabled>Connect</button>
</div>

<div id="statusBox" style="display:none" class="card">
  <div id="statusMsg" class="status"></div>
</div>

<script>
var selSSID='',nets=[];
// SSIDs come from anyone broadcasting nearby, so never insert them as raw HTML
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return '&#'+c.charCodeAt(0)+';';});}
function scan(){
  document.getElementById('nets').innerHTML='<div class="status"><div class="spinner"></div>Scanning...</div>';
  fetch('/scan').then(r=>r.json()).then(d=>{
    var h='';
    nets=d;
    d.forEach((n,idx)=>{
      var b=n.rssi>-50?4:n.rssi>-65?3:n.rssi>-80?2:1;
      var bars='<div class="bars">';
      for(var i=1;i<=4;i++) bars+='<span class="'+(i<=b?'on':'')+'"></span>';
      bars+='</div>';
      var lock=n.enc?'&#128274;':'';
      h+='<div class="net" onclick="pick(this,'+idx+')">';
      h+='<span class="name">'+esc(n.ssid)+'</span>';
      h+='<span class="rssi">'+n.rssi+'dBm</span>'+bars;
      h+='<span class="lock">'+lock+'</span></div>';
    });
    if(!h) h='<div class="status">No networks found</div>';
    document.getElementById('nets').innerHTML=h;
  }).catch(()=>{
    document.getElementById('nets').innerHTML='<div class="status err">Scan failed</div>';
  });
}
function pick(el,idx){
  var ssid=nets[idx].ssid;
  document.querySelectorAll('.net').forEach(n=>n.classList.remove('sel'));
  el.classList.add('sel');
  selSSID=ssid;
  document.getElementById('selInfo').style.display='block';
  document.getElementById('selName').textContent=ssid;
  document.getElementById('btn').disabled=false;
}
function connect(){
  if(!selSSID)return;
  var pass=document.getElementById('pass').value;
  var addr=document.getElementById('addr').value;
  document.getElementById('btn').disabled=true;
  document.getElementById('btn').textContent='Connecting...';
  document.getElementById('statusBox').style.display='block';
  document.getElementById('statusMsg').className='status';
  document.getElementById('statusMsg').innerHTML='<div class="spinner"></div>Connecting to '+esc(selSSID)+'...';
  fetch('/connect',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'ssid='+encodeURIComponent(selSSID)+'&pass='+encodeURIComponent(pass)+'&addr='+encodeURIComponent(addr)
  }).then(r=>r.json()).then(d=>{
    if(d.ok){
      document.getElementById('statusMsg').className='status ok';
      document.getElementById('statusMsg').innerHTML='&#10003; Connected! IP: '+esc(d.ip)+'<br><br>The tracker is starting. You can reconnect your phone to your normal WiFi.';
    } else {
      document.getElementById('statusMsg').className='status err';
      document.getElementById('statusMsg').innerHTML='&#10007; '+esc(d.error);
      document.getElementById('btn').disabled=false;
      document.getElementById('btn').textContent='Connect';
    }
  }).catch(()=>{
    document.getElementById('statusMsg').className='status err';
    document.getElementById('statusMsg').innerHTML='&#10007; Connection error';
    document.getElementById('btn').disabled=false;
    document.getElementById('btn').textContent='Connect';
  });
}
scan();
</script>
</body>
</html>
)rawliteral";

// ============================================================
// Implementation
// ============================================================

void WiFiPortal::startAP() {
  WiFi.mode(WIFI_AP_STA);

  // Generate unique AP name using last 4 of MAC
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  apName = String("AirTracker_") + suffix;

  WiFi.softAP(apName.c_str());
  delay(100);

  Serial.printf("[WiFi] AP started: %s @ %s\n",
    apName.c_str(), WiFi.softAPIP().toString().c_str());

  // DNS server - redirect all domains to our IP (captive portal)
  dnsServer = new DNSServer();
  dnsServer->start(53, "*", WiFi.softAPIP());

  // Web server
  webServer = new WebServer(80);
  setupRoutes();
  webServer->begin();

  state = PORTAL_AP_ACTIVE;
}

void WiFiPortal::stopAP() {
  if (dnsServer) {
    dnsServer->stop();
    delete dnsServer;
    dnsServer = nullptr;
  }
  if (webServer) {
    webServer->stop();
    delete webServer;
    webServer = nullptr;
  }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  state = PORTAL_IDLE;
}

void WiFiPortal::handleClient() {
  if (dnsServer)  dnsServer->processNextRequest();
  if (webServer)  webServer->handleClient();
}

bool WiFiPortal::connectToWiFi(const String& ssid, const String& pass, int timeoutSec) {
  state = PORTAL_CONNECTING;
  Serial.printf("[WiFi] Connecting to '%s'...\n", ssid.c_str());

  WiFi.begin(ssid.c_str(), pass.c_str());

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if ((millis() - start) > (unsigned long)(timeoutSec * 1000)) {
      Serial.println("[WiFi] Connection timeout");
      state = PORTAL_FAILED;
      return false;
    }
    delay(250);
  }

  Serial.printf("[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
  state = PORTAL_CONNECTED;
  return true;
}

bool WiFiPortal::isConnected() {
  return WiFi.status() == WL_CONNECTED;
}

String WiFiPortal::getLocalIP() {
  return WiFi.localIP().toString();
}

String WiFiPortal::getConnectedSSID() {
  return WiFi.SSID();
}

// ============================================================
// Web Server Routes
// ============================================================

void WiFiPortal::setupRoutes() {
  webServer->on("/",         HTTP_GET,  [this]() { handleRoot(); });
  webServer->on("/scan",     HTTP_GET,  [this]() { handleScan(); });
  webServer->on("/connect",  HTTP_POST, [this]() { handleConnect(); });
  webServer->on("/status",   HTTP_GET,  [this]() { handleStatus(); });
  webServer->onNotFound(                [this]() { handleNotFound(); });
}

void WiFiPortal::handleRoot() {
  webServer->send(200, "text/html", FPSTR(PORTAL_HTML));
}

void WiFiPortal::handleScan() {
  webServer->send(200, "application/json", scanNetworksJSON());
}

void WiFiPortal::handleConnect() {
  String ssid = webServer->arg("ssid");
  String pass = webServer->arg("pass");
  String addr = webServer->arg("addr");

  if (ssid.isEmpty()) {
    webServer->send(200, "application/json", "{\"ok\":false,\"error\":\"No SSID provided\"}");
    return;
  }

  // Notify callback
  if (credsCb) {
    credsCb(ssid, pass, addr);
  }

  // Attempt connection (keep AP alive so user gets response)
  bool ok = connectToWiFi(ssid, pass, 15);

  if (ok) {
    String ip = WiFi.localIP().toString();
    webServer->send(200, "application/json",
      "{\"ok\":true,\"ip\":\"" + ip + "\"}");
  } else {
    webServer->send(200, "application/json",
      "{\"ok\":false,\"error\":\"Could not connect. Check password.\"}");
  }
}

void WiFiPortal::handleStatus() {
  String json = "{\"state\":" + String((int)state) +
    ",\"connected\":" + String(isConnected() ? "true" : "false") +
    ",\"ip\":\"" + getLocalIP() + "\"}";
  webServer->send(200, "application/json", json);
}

void WiFiPortal::handleNotFound() {
  // Redirect all unknown URLs to the portal (captive portal behavior)
  webServer->sendHeader("Location", "http://192.168.4.1/");
  webServer->send(302, "text/plain", "Redirecting...");
}

// ============================================================
// WiFi Scanning
// ============================================================

String WiFiPortal::scanNetworksJSON() {
  int n = WiFi.scanNetworks();

  // Deduplicate SSIDs, keep strongest signal
  struct NetInfo { String ssid; int rssi; bool enc; };
  NetInfo nets[32];
  int count = 0;

  for (int i = 0; i < n && count < 32; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;

    // Check for duplicate
    bool found = false;
    for (int j = 0; j < count; j++) {
      if (nets[j].ssid == ssid) {
        if (WiFi.RSSI(i) > nets[j].rssi) {
          nets[j].rssi = WiFi.RSSI(i);
        }
        found = true;
        break;
      }
    }
    if (!found) {
      nets[count].ssid = ssid;
      nets[count].rssi = WiFi.RSSI(i);
      nets[count].enc  = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
      count++;
    }
  }

  // Sort by signal strength (strongest first)
  for (int i = 0; i < count - 1; i++) {
    for (int j = i + 1; j < count; j++) {
      if (nets[j].rssi > nets[i].rssi) {
        NetInfo tmp = nets[i];
        nets[i] = nets[j];
        nets[j] = tmp;
      }
    }
  }

  // Serialize with ArduinoJson so quotes, backslashes and control
  // characters in SSIDs are escaped correctly
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < count; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = nets[i].ssid;
    o["rssi"] = nets[i].rssi;
    o["enc"]  = nets[i].enc;
  }
  String json;
  serializeJson(doc, json);

  WiFi.scanDelete();
  return json;
}
