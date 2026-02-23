#include "web_dashboard.h"
#include "config_store.h"
#include "airplane_api.h"
#include "battery_monitor.h"
#include <WiFi.h>

WebDashboard gDashboard;

// ============================================================
// Login Page HTML
// ============================================================
static const char LOGIN_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Airplane Tracker - Login</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:-apple-system,sans-serif;background:#0a0a0a;color:#e0e0e0;display:flex;align-items:center;justify-content:center;min-height:100vh}
.card{background:#1a1a1a;border:1px solid #333;border-radius:12px;padding:32px;width:340px;text-align:center}
h1{font-size:20px;margin-bottom:8px;color:#fff}
p{color:#888;font-size:13px;margin-bottom:20px}
input{width:100%;padding:12px;background:#111;border:1px solid #333;border-radius:8px;color:#fff;font-size:14px;outline:none;margin-bottom:12px}
input:focus{border-color:#4a9eff}
button{width:100%;padding:12px;background:#4a9eff;color:#fff;border:none;border-radius:8px;font-size:14px;cursor:pointer}
.err{color:#f44;font-size:13px;margin-bottom:10px;display:none}
</style>
</head>
<body>
<div class="card">
  <h1>&#9992; Airplane Tracker</h1>
  <p>Enter dashboard password</p>
  <div class="err" id="err">Incorrect password</div>
  <input type="password" id="pw" placeholder="Password" autofocus>
  <button onclick="login()">Login</button>
</div>
<script>
var p=new URLSearchParams(location.search);
if(p.get('err'))document.getElementById('err').style.display='block';
document.getElementById('pw').addEventListener('keydown',function(e){if(e.key==='Enter')login();});
function login(){
  fetch('/api/login',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'password='+encodeURIComponent(document.getElementById('pw').value)
  }).then(r=>r.json()).then(d=>{
    if(d.ok)location='/';
    else{document.getElementById('err').style.display='block';document.getElementById('pw').value='';}
  });
}
</script>
</body>
</html>
)rawliteral";

// ============================================================
// Dashboard HTML
// ============================================================
static const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Airplane Tracker Dashboard</title>
<style>
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:-apple-system,sans-serif;background:#0a0a0a;color:#e0e0e0;max-width:600px;margin:0 auto;padding:16px}
h1{font-size:22px;text-align:center;margin:12px 0;color:#fff}
.sub{text-align:center;color:#888;margin-bottom:20px;font-size:13px}
.card{background:#1a1a1a;border:1px solid #333;border-radius:12px;padding:16px;margin-bottom:16px}
.card h2{font-size:14px;color:#4a9eff;text-transform:uppercase;letter-spacing:1px;margin-bottom:12px}
.stat{display:flex;justify-content:space-between;padding:8px 0;border-bottom:1px solid #222}
.stat:last-child{border:none}
.stat .k{color:#888;font-size:13px}
.stat .v{color:#fff;font-size:13px;text-align:right}
label{display:block;font-size:13px;color:#aaa;margin:10px 0 4px}
input[type=text],input[type=number],input[type=password]{width:100%;padding:10px;background:#111;border:1px solid #333;border-radius:8px;color:#fff;font-size:14px;outline:none}
input:focus{border-color:#4a9eff}
button{padding:12px 20px;background:#4a9eff;color:#fff;border:none;border-radius:8px;font-size:14px;cursor:pointer;margin:4px}
button:hover{background:#3a8eef}
.btn-danger{background:#c0392b}
.btn-danger:hover{background:#e74c3c}
.btn-green{background:#27ae60}
.btn-green:hover{background:#2ecc71}
.btn-sm{padding:6px 12px;font-size:12px;margin:2px}
.msg{padding:10px;border-radius:6px;margin:10px 0;text-align:center;display:none}
.msg.ok{display:block;background:#1a3a1a;color:#4caf50;border:1px solid #2a5a2a}
.msg.err{display:block;background:#3a1a1a;color:#f44;border:1px solid #5a2a2a}
table{width:100%;border-collapse:collapse;font-size:13px}
th{text-align:left;color:#888;padding:6px 4px;border-bottom:1px solid #333;font-size:11px;text-transform:uppercase}
td{padding:6px 4px;border-bottom:1px solid #222;color:#e0e0e0}
.refresh-btn{background:none;border:1px solid #333;color:#888;font-size:12px;padding:6px 12px;margin:8px 0}
#status{font-size:12px;color:#888;text-align:center;margin:8px 0}
.chip{display:inline-block;background:#222;border:1px solid #444;border-radius:20px;padding:4px 12px;margin:3px;font-size:13px;color:#fff}
.chip .hex{color:#4a9eff;font-size:11px;margin-left:4px}
.chip .pending{color:#f90;font-size:11px;margin-left:4px;cursor:pointer}
.chip .x{color:#f44;cursor:pointer;margin-left:6px;font-weight:bold}
.add-row{display:flex;gap:8px;margin-top:8px}
.add-row input{flex:1}
.add-row button{flex-shrink:0}
.hint{color:#666;font-size:12px;margin-top:6px}
.row2{display:flex;gap:10px;align-items:end}
.row2>div{flex:1}
.section{border-top:1px solid #333;padding-top:12px;margin-top:12px}
</style>
</head>
<body>
<h1>&#9992; Airplane Tracker</h1>
<p class="sub">Dashboard &mdash; Mode: <span id="sMode">Nearby</span></p>

<div class="card">
  <h2>Status</h2>
  <div class="stat"><span class="k">WiFi</span><span class="v" id="sWifi">-</span></div>
  <div class="stat"><span class="k">IP Address</span><span class="v" id="sIP">-</span></div>
  <div class="stat"><span class="k">Hostname</span><span class="v" id="sHost">-</span></div>
  <div class="stat"><span class="k">Location</span><span class="v" id="sLoc">-</span></div>
  <div class="stat"><span class="k">Coordinates</span><span class="v" id="sCoords">-</span></div>
  <div class="stat"><span class="k">Battery</span><span class="v" id="sBatt">-</span></div>
  <div class="stat"><span class="k">Aircraft Nearby</span><span class="v" id="sCount">-</span></div>
  <div class="stat"><span class="k">Poll Interval</span><span class="v" id="sPoll">-</span></div>
  <div style="text-align:center;margin-top:12px">
    <button class="btn-green" onclick="refreshNow()">&#8635; Refresh Now</button>
  </div>
</div>

<div class="card">
  <h2>&#9992; Tracked Flights</h2>
  <p style="color:#888;font-size:13px;margin-bottom:10px">Track any aircraft worldwide by tail number or callsign. Landing alert plays through speaker!</p>
  <div id="trkMsg" class="msg"></div>
  <div id="trkList"></div>
  <div class="add-row">
    <input type="text" id="trkInput" placeholder="e.g. N489AM, UAL1234, SWA100" maxlength="10" style="text-transform:uppercase">
    <button class="btn-sm" onclick="addFlight()">+ Add</button>
  </div>
  <p class="hint">Enter tail number (N489AM) or callsign. ICAO24 hex is auto-resolved via hexdb.io for worldwide tracking. Click &#9888; to retry lookup.</p>
</div>

<div class="card">
  <h2>Nearby Aircraft</h2>
  <table>
    <thead><tr><th>Flight</th><th>Alt</th><th>Speed</th><th>Dist</th><th>Dir</th><th>Country</th></tr></thead>
    <tbody id="aList"><tr><td colspan="6" style="text-align:center;color:#666">Loading...</td></tr></tbody>
  </table>
  <button class="refresh-btn" onclick="loadAircraft()">&#8635; Refresh</button>
</div>

<div class="card">
  <h2>Settings</h2>
  <div id="saveMsg" class="msg"></div>
  <label>Address</label>
  <input type="text" id="cfgAddr" placeholder="123 Main St, City, State">
  <div class="row2">
    <div><label>Detection Radius (miles)</label><input type="number" id="cfgRadius" value="15" min="1" max="100"></div>
    <div><label>Update Interval (seconds)</label><input type="number" id="cfgPoll" value="300" min="10" max="3600"></div>
  </div>
  <div class="section">
    <h2 style="font-size:12px;margin-bottom:8px">OpenSky Credentials (optional)</h2>
    <p class="hint" style="margin-bottom:8px">Free account at <a href="https://opensky-network.org" target="_blank" style="color:#4a9eff">opensky-network.org</a> &mdash; ~400 req/day vs ~10.</p>
    <div class="row2">
      <div><label>Username</label><input type="text" id="cfgOskyUser" placeholder="OpenSky username"></div>
      <div><label>Password</label><input type="password" id="cfgOskyPass" placeholder="OpenSky password"></div>
    </div>
  </div>
  <div class="section">
    <h2 style="font-size:12px;margin-bottom:8px">Dashboard Password (optional)</h2>
    <p class="hint" style="margin-bottom:8px">Protect this dashboard. Leave blank to remove.</p>
    <label>Dashboard Password</label>
    <input type="password" id="cfgDashPass" placeholder="Leave blank to keep/disable">
    <p class="hint" id="passStatus"></p>
  </div>
  <div style="margin-top:16px;text-align:right"><button onclick="saveConfig()">Save Settings</button></div>
</div>

<div class="card">
  <h2>Device</h2>
  <p style="color:#888;font-size:13px;margin-bottom:12px">Reset clears all settings and restarts in setup mode.</p>
  <button class="btn-danger" onclick="if(confirm('Reset all settings?'))resetDevice()">Factory Reset</button>
</div>

<p id="status">Auto-refreshing every 10s</p>

<script>
var trackedFlights=[];
function loadConfig(){
  fetch('/api/config').then(r=>r.json()).then(d=>{
    document.getElementById('sWifi').textContent=d.ssid||'-';
    document.getElementById('sIP').textContent=d.ip||'-';
    document.getElementById('sHost').textContent=d.hostname+'.local';
    document.getElementById('sLoc').textContent=d.address||'Auto-detected';
    document.getElementById('sCoords').textContent=d.lat.toFixed(4)+', '+d.lon.toFixed(4);
    document.getElementById('sBatt').textContent=d.battery>=0?d.battery+'%':'N/A';
    document.getElementById('cfgAddr').value=d.address||'';
    document.getElementById('cfgRadius').value=d.radius;
    document.getElementById('cfgPoll').value=d.poll_sec||300;
    document.getElementById('sMode').textContent=d.mode||'Nearby';
    document.getElementById('sPoll').textContent=(d.poll_sec||300)+'s';
    document.getElementById('cfgOskyUser').value=d.osky_user||'';
    document.getElementById('passStatus').textContent=d.has_pass?'Password is set':'No password set';
  });
}
function loadTracked(){
  fetch('/api/tracked').then(r=>r.json()).then(d=>{
    trackedFlights=d.flights||[];
    renderTracked();
  });
}
function renderTracked(){
  var el=document.getElementById('trkList');
  if(trackedFlights.length===0){
    el.innerHTML='<p style="color:#666;font-size:13px;text-align:center;padding:10px">No flights tracked yet</p>';
    return;
  }
  var h='';
  trackedFlights.forEach(function(f,i){
    h+='<span class="chip">'+f.callsign;
    if(f.icao24){
      h+='<span class="hex">['+f.icao24+']</span>';
    } else {
      h+='<span class="pending" onclick="retryLookup('+i+')" title="Click to retry ICAO24 lookup">&#9888;</span>';
    }
    h+='<span class="x" onclick="removeFlight('+i+')">&times;</span></span>';
  });
  el.innerHTML=h;
}
function addFlight(){
  var inp=document.getElementById('trkInput');
  var cs=inp.value.trim().toUpperCase();
  if(!cs)return;
  if(trackedFlights.length>=10){showTrkMsg('Maximum 10 flights',true);return;}
  for(var i=0;i<trackedFlights.length;i++){if(trackedFlights[i].callsign===cs){showTrkMsg('Already tracking '+cs,true);return;}}
  showTrkMsg('Adding '+cs+' (looking up ICAO24)...',false);
  fetch('/api/tracked',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'action=add&callsign='+encodeURIComponent(cs)
  }).then(r=>r.json()).then(d=>{
    if(d.ok){
      inp.value='';
      loadTracked();
      if(d.icao24) showTrkMsg('Tracking '+cs+' ['+d.icao24+']',false);
      else showTrkMsg('Tracking '+cs+' (ICAO24 not found - limited tracking)',true);
    } else showTrkMsg(d.error||'Error',true);
  });
}
function removeFlight(idx){
  var cs=trackedFlights[idx].callsign;
  fetch('/api/tracked',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'action=remove&callsign='+encodeURIComponent(cs)
  }).then(r=>r.json()).then(d=>{if(d.ok){loadTracked();showTrkMsg('Removed '+cs,false);}});
}
function retryLookup(idx){
  var cs=trackedFlights[idx].callsign;
  showTrkMsg('Retrying lookup for '+cs+'...',false);
  fetch('/api/tracked',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'action=resolve&callsign='+encodeURIComponent(cs)
  }).then(r=>r.json()).then(d=>{
    loadTracked();
    if(d.icao24) showTrkMsg(cs+' resolved: '+d.icao24,false);
    else showTrkMsg('Could not resolve '+cs,true);
  });
}
function showTrkMsg(msg,isErr){
  var m=document.getElementById('trkMsg');
  m.className='msg '+(isErr?'err':'ok');m.textContent=msg;
  setTimeout(function(){m.style.display='none';m.className='msg';},4000);
}
function loadAircraft(){
  fetch('/api/aircraft').then(r=>r.json()).then(d=>{
    document.getElementById('sCount').textContent=d.length;
    var h='';
    if(!d.length){
      h='<tr><td colspan="6" style="text-align:center;color:#666">No aircraft in range</td></tr>';
    } else {
      d.forEach(a=>{
        var g=a.on_ground?' (GND)':'';
        h+='<tr><td><b>'+a.callsign+'</b>'+g+'</td><td>'+a.alt_ft+'ft</td><td>'+a.speed_kt+'kt</td><td>'+a.dist_mi+'mi</td><td>'+a.dir+'</td><td>'+a.country+'</td></tr>';
      });
    }
    document.getElementById('aList').innerHTML=h;
  });
}
function saveConfig(){
  var b='address='+encodeURIComponent(document.getElementById('cfgAddr').value);
  b+='&radius='+document.getElementById('cfgRadius').value;
  b+='&poll_sec='+document.getElementById('cfgPoll').value;
  b+='&osky_user='+encodeURIComponent(document.getElementById('cfgOskyUser').value);
  var op=document.getElementById('cfgOskyPass').value;if(op)b+='&osky_pass='+encodeURIComponent(op);
  b+='&dash_pass='+encodeURIComponent(document.getElementById('cfgDashPass').value);
  fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b
  }).then(r=>r.json()).then(d=>{
    var m=document.getElementById('saveMsg');
    m.className='msg '+(d.ok?'ok':'err');m.textContent=d.ok?'Settings saved!'+(d.geocoded?' Location updated.':''):'Error';
    setTimeout(()=>{m.style.display='none';m.className='msg';},3000);
    document.getElementById('cfgDashPass').value='';loadConfig();
  });
}
function refreshNow(){
  fetch('/api/refresh',{method:'POST'}).then(r=>r.json()).then(d=>{
    if(d.ok){document.getElementById('status').textContent='Refresh requested!';setTimeout(()=>{loadAircraft();loadConfig();},3000);}
  });
}
function resetDevice(){fetch('/api/reset',{method:'POST'}).then(()=>alert('Resetting...'));}
document.getElementById('trkInput').addEventListener('keydown',function(e){if(e.key==='Enter')addFlight();});
loadConfig();loadTracked();loadAircraft();
setInterval(()=>{loadConfig();loadAircraft();},10000);
</script>
</body>
</html>
)rawliteral";

// ============================================================
// mDNS Hostname Negotiation
// ============================================================
void WebDashboard::resolveHostname() {
  String base = "airplanetracker";
  hostname = base;
  if (!MDNS.begin("_probe_temp")) { MDNS.end(); return; }
  for (int s = 1; s <= 10; s++) {
    String t = (s == 1) ? base : base + String(s);
    IPAddress r = MDNS.queryHost(t.c_str(), 2000);
    if (r == IPAddress(0,0,0,0) || r == WiFi.localIP()) { hostname = t; break; }
  }
  MDNS.end();
}

// ============================================================
// Auth
// ============================================================
bool WebDashboard::checkAuth() {
  if (gConfig.config.dashboard_pass.isEmpty()) return true;
  String cookie = server->header("Cookie");
  return (cookie.indexOf("session=" + sessionToken) >= 0 && !sessionToken.isEmpty());
}

// ============================================================
// Begin
// ============================================================
void WebDashboard::begin() {
  resolveHostname();
  gConfig.config.hostname = hostname;
  gConfig.save();
  sessionToken = String(esp_random(), HEX) + String(esp_random(), HEX);

  if (MDNS.begin(hostname.c_str())) {
    MDNS.addService("http", "tcp", 80);
  }

  server = new WebServer(80);
  const char* hk[] = {"Cookie"};
  server->collectHeaders(hk, 1);
  setupRoutes();
  server->begin();
  Serial.printf("[Dashboard] http://%s.local/\n", hostname.c_str());
}

void WebDashboard::handleClient() { if (server) server->handleClient(); }
String WebDashboard::getHostname() { return hostname; }

// ============================================================
// Routes
// ============================================================
void WebDashboard::setupRoutes() {
  server->on("/",            HTTP_GET,  [this]() { handleDashboard(); });
  server->on("/login",       HTTP_GET,  [this]() { handleLogin(); });
  server->on("/api/login",   HTTP_POST, [this]() {
    if (server->arg("password") == gConfig.config.dashboard_pass) {
      server->sendHeader("Set-Cookie", "session=" + sessionToken + "; Path=/; HttpOnly");
      server->send(200, "application/json", "{\"ok\":true}");
    } else {
      server->send(200, "application/json", "{\"ok\":false}");
    }
  });
  server->on("/api/config",   HTTP_GET,  [this]() { handleGetConfig(); });
  server->on("/api/config",   HTTP_POST, [this]() { handleSetConfig(); });
  server->on("/api/aircraft",  HTTP_GET,  [this]() { handleGetAircraft(); });
  server->on("/api/tracked",   HTTP_GET,  [this]() { handleGetTracked(); });
  server->on("/api/tracked",   HTTP_POST, [this]() { handleSetTracked(); });
  server->on("/api/refresh",   HTTP_POST, [this]() { handleRefresh(); });
  server->on("/api/reset",    HTTP_POST, [this]() { handleReset(); });
  server->onNotFound([this]() { handleNotFound(); });
}

void WebDashboard::handleLogin() {
  server->send(200, "text/html", FPSTR(LOGIN_HTML));
}

void WebDashboard::handleDashboard() {
  if (!checkAuth()) { server->sendHeader("Location", "/login"); server->send(302); return; }
  server->send(200, "text/html", FPSTR(DASHBOARD_HTML));
}

void WebDashboard::handleGetConfig() {
  if (!checkAuth()) { server->send(401, "application/json", "{\"error\":\"Unauthorized\"}"); return; }
  char buf[640];
  snprintf(buf, sizeof(buf),
    "{\"ssid\":\"%s\",\"ip\":\"%s\",\"hostname\":\"%s\","
    "\"address\":\"%s\",\"lat\":%.6f,\"lon\":%.6f,"
    "\"radius\":%.0f,\"battery\":%d,\"mode\":\"%s\","
    "\"poll_sec\":%d,\"osky_user\":\"%s\",\"has_pass\":%s}",
    WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), hostname.c_str(),
    gConfig.config.address.c_str(), gConfig.config.latitude, gConfig.config.longitude,
    gConfig.config.radius_miles, gBattery.getPercent(), currentModeName.c_str(),
    gConfig.config.poll_interval_sec, gConfig.config.opensky_user.c_str(),
    gConfig.config.dashboard_pass.isEmpty() ? "false" : "true");
  server->send(200, "application/json", buf);
}

void WebDashboard::handleSetConfig() {
  if (!checkAuth()) { server->send(401, "application/json", "{\"error\":\"Unauthorized\"}"); return; }

  String addr = server->arg("address");
  String radius = server->arg("radius");
  String pollSec = server->arg("poll_sec");
  bool geocoded = false;

  if (!radius.isEmpty()) { float r = radius.toFloat(); if (r >= 1 && r <= 100) gConfig.config.radius_miles = r; }
  if (!pollSec.isEmpty()) { int p = pollSec.toInt(); if (p >= 10 && p <= 3600) gConfig.config.poll_interval_sec = p; }

  if (server->hasArg("osky_user")) gConfig.config.opensky_user = server->arg("osky_user");
  if (server->hasArg("osky_pass") && !server->arg("osky_pass").isEmpty()) gConfig.config.opensky_pass = server->arg("osky_pass");
  gAirplanes.setAuth(gConfig.config.opensky_user, gConfig.config.opensky_pass);

  if (server->hasArg("dash_pass")) {
    String dp = server->arg("dash_pass");
    if (dp.isEmpty()) {
      gConfig.config.dashboard_pass = "";
    } else {
      gConfig.config.dashboard_pass = dp;
      sessionToken = String(esp_random(), HEX) + String(esp_random(), HEX);
      server->sendHeader("Set-Cookie", "session=" + sessionToken + "; Path=/; HttpOnly");
    }
  }

  if (addr != gConfig.config.address) {
    gConfig.config.address = addr;
    if (!addr.isEmpty()) {
      float lat, lon;
      if (gAirplanes.geocodeAddress(addr, lat, lon)) {
        gConfig.config.latitude = lat; gConfig.config.longitude = lon;
        gConfig.config.location_set = true; geocoded = true;
      }
    }
  }

  gConfig.save();
  server->send(200, "application/json", "{\"ok\":true,\"geocoded\":" + String(geocoded ? "true" : "false") + "}");
}

void WebDashboard::handleGetAircraft() {
  if (!checkAuth()) { server->send(401, "application/json", "{\"error\":\"Unauthorized\"}"); return; }
  String json = "[";
  for (int i = 0; i < (int)gAirplanes.aircraft.size(); i++) {
    if (i > 0) json += ",";
    const AircraftInfo& a = gAirplanes.aircraft[i];
    char buf[256];
    snprintf(buf, sizeof(buf),
      "{\"callsign\":\"%s\",\"alt_ft\":%d,\"speed_kt\":%d,"
      "\"dist_mi\":\"%.1f\",\"dir\":\"%s\",\"country\":\"%s\","
      "\"heading\":%.0f,\"lat\":%.4f,\"lon\":%.4f,\"on_ground\":%s}",
      a.callsign.c_str(), (int)(a.altitude_m * 3.28084f), (int)(a.velocity_ms * 1.94384f),
      a.distance_miles, a.direction.c_str(), a.origin_country.c_str(),
      a.heading, a.latitude, a.longitude, a.on_ground ? "true" : "false");
    json += buf;
  }
  json += "]";
  server->send(200, "application/json", json);
}

// ============================================================
// Tracked Flights API (with ICAO24 resolution)
// ============================================================

void WebDashboard::handleGetTracked() {
  if (!checkAuth()) { server->send(401, "application/json", "{\"error\":\"Unauthorized\"}"); return; }

  // Return callsigns AND their cached ICAO24 hex codes
  String json = "{\"flights\":[";
  for (int i = 0; i < gConfig.config.tracked_count; i++) {
    if (i > 0) json += ",";
    json += "{\"callsign\":\"" + gConfig.config.tracked_flights[i] + "\","
            "\"icao24\":\"" + gConfig.config.tracked_icao24[i] + "\"}";
  }
  json += "]}";
  server->send(200, "application/json", json);
}

void WebDashboard::handleSetTracked() {
  if (!checkAuth()) { server->send(401, "application/json", "{\"error\":\"Unauthorized\"}"); return; }

  String action   = server->arg("action");
  String callsign = server->arg("callsign");
  callsign.trim();
  callsign.toUpperCase();

  if (callsign.isEmpty()) {
    server->send(200, "application/json", "{\"ok\":false,\"error\":\"Empty callsign\"}");
    return;
  }

  if (action == "add") {
    if (gConfig.config.tracked_count >= 10) {
      server->send(200, "application/json", "{\"ok\":false,\"error\":\"Max 10 flights\"}");
      return;
    }
    for (int i = 0; i < gConfig.config.tracked_count; i++) {
      if (gConfig.config.tracked_flights[i] == callsign) {
        server->send(200, "application/json", "{\"ok\":false,\"error\":\"Already tracked\"}");
        return;
      }
    }

    // Look up ICAO24 hex via hexdb.io (blocks for a few seconds)
    Serial.printf("[Dashboard] Resolving ICAO24 for %s...\n", callsign.c_str());
    String hex = gAirplanes.lookupICAO24(callsign);

    int idx = gConfig.config.tracked_count;
    gConfig.config.tracked_flights[idx] = callsign;
    gConfig.config.tracked_icao24[idx]  = hex;
    gConfig.config.tracked_count++;
    gConfig.save();

    String resp = "{\"ok\":true,\"icao24\":\"" + hex + "\"}";
    server->send(200, "application/json", resp);
  }
  else if (action == "resolve") {
    // Re-try ICAO24 lookup for an existing flight
    int idx = -1;
    for (int i = 0; i < gConfig.config.tracked_count; i++) {
      if (gConfig.config.tracked_flights[i] == callsign) { idx = i; break; }
    }
    if (idx < 0) {
      server->send(200, "application/json", "{\"ok\":false,\"error\":\"Not found\"}");
      return;
    }

    String hex = gAirplanes.lookupICAO24(callsign);
    if (!hex.isEmpty()) {
      gConfig.config.tracked_icao24[idx] = hex;
      gConfig.save();
    }
    server->send(200, "application/json", "{\"ok\":true,\"icao24\":\"" + hex + "\"}");
  }
  else if (action == "remove") {
    bool found = false;
    for (int i = 0; i < gConfig.config.tracked_count; i++) {
      if (gConfig.config.tracked_flights[i] == callsign) {
        for (int j = i; j < gConfig.config.tracked_count - 1; j++) {
          gConfig.config.tracked_flights[j] = gConfig.config.tracked_flights[j + 1];
          gConfig.config.tracked_icao24[j]  = gConfig.config.tracked_icao24[j + 1];
        }
        gConfig.config.tracked_count--;
        found = true;
        break;
      }
    }
    gConfig.save();
    server->send(200, "application/json", found ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"Not found\"}");
  }
  else {
    server->send(200, "application/json", "{\"ok\":false,\"error\":\"Bad action\"}");
  }
}

void WebDashboard::handleRefresh() {
  if (!checkAuth()) { server->send(401, "application/json", "{\"error\":\"Unauthorized\"}"); return; }
  refreshRequested = true;
  server->send(200, "application/json", "{\"ok\":true}");
}

void WebDashboard::handleReset() {
  if (!checkAuth()) { server->send(401, "application/json", "{\"error\":\"Unauthorized\"}"); return; }
  server->send(200, "application/json", "{\"ok\":true}");
  delay(500);
  gConfig.clear();
  ESP.restart();
}

void WebDashboard::handleNotFound() {
  server->sendHeader("Location", "/");
  server->send(302, "text/plain", "Redirecting...");
}
