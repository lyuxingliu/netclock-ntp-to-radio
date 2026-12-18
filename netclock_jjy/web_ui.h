#pragma once

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <Updater.h>
#include <DNSServer.h>
#include <sys/time.h>
#include "config.h"
#include "ntp_client.h"
#include "jjy_encoder.h"

extern bool apActive;
extern bool otaInProgress;
extern float currentTxPowerDbm;
extern bool wifiInLightSleep;
extern uint32_t sleepWakeCount;
extern void requestWifiReconnect();
extern void resetPowerIdleTimer();
extern void resetAdaptiveTxPower();
extern void noteWebHttpActivity();
extern uint32_t getSleepCountdownSec();

static ESP8266WebServer server(80);
static DNSServer dnsServer;

static bool otaAuthorized = false;
static bool otaCsrfValid = false;
static bool otaRejectedBusy = false;
static bool otaStartedHere = false;
static String otaError;

static constexpr uint8_t MAX_WEB_SESSIONS = 4;
static constexpr uint32_t SESSION_IDLE_MS = 30UL * 60UL * 1000UL;
static constexpr uint8_t MAX_LOGIN_FAILS = 5;
static constexpr uint32_t LOGIN_LOCK_MS = 60000UL;

struct WebSession {
  char token[33];
  char csrf[17];
  uint32_t lastSeenMs;
  bool active;
};

static WebSession webSessions[MAX_WEB_SESSIONS];
static uint8_t loginFailCount = 0;
static uint32_t loginLockUntilMs = 0;
static uint32_t scheduledRebootMs = 0;

static const char LOGIN_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NTP 電波對時轉換器 - 登入</title>
<style>
*{box-sizing:border-box}
body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;background:#0f172a;color:#e2e8f0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"Noto Sans TC",sans-serif;padding:16px}
.card{width:100%;max-width:360px;background:#1e293b;border:1px solid #334155;border-radius:14px;padding:24px;box-shadow:0 12px 32px rgba(0,0,0,.4)}
h1{margin:0 0 6px;font-size:20px;color:#38bdf8}
p{margin:0 0 18px;font-size:13px;color:#94a3b8}
label{display:block;font-size:13px;margin:12px 0 6px;color:#cbd5e1}
input{width:100%;padding:10px 12px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#f8fafc;font-size:15px}
button{width:100%;margin-top:18px;padding:11px;border:0;border-radius:8px;background:#0284c7;color:#fff;font-size:15px;font-weight:600;cursor:pointer}
button:hover{background:#0369a1}
.err{background:#7f1d1d;color:#fecaca;padding:8px 12px;border-radius:8px;font-size:13px;margin-bottom:12px;display:none}
</style>
</head>
<body>
<div class="card">
  <h1>NTP 電波對時轉換器</h1>
  <p>NTP to Radio Time Sync 網路對時控制器</p>
  <div id="err" class="err">帳號或密碼錯誤</div>
  <form method="POST" action="/login">
    <label for="u">帳號</label>
    <input id="u" name="username" autocomplete="username" required autofocus>
    <label for="p">密碼</label>
    <input id="p" name="password" type="password" autocomplete="current-password" required>
    <button type="submit">登入系統</button>
  </form>
</div>
<script>
if(location.search.indexOf('err=2')>=0){const e=document.getElementById('err');e.textContent='登入錯誤次數過多，請 60 秒後再試';e.style.display='block';}
else if(location.search.indexOf('err=1')>=0){document.getElementById('err').style.display='block';}
</script>
</body>
</html>)HTML";

static const char UPDATE_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NTP 電波對時轉換器 - OTA 韌體更新</title>
<style>
*{box-sizing:border-box}
body{margin:0;min-height:100vh;background:#0f172a;color:#e2e8f0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"Noto Sans TC",sans-serif;padding:16px}
.wrap{max-width:560px;margin:0 auto}
.top{display:flex;justify-content:space-between;align-items:center;gap:12px;margin-bottom:16px;padding:14px 16px;background:#1e293b;border:1px solid #334155;border-radius:12px}
.top h1{margin:0;font-size:18px;color:#38bdf8}
.nav{display:flex;gap:8px}
.navbtn{padding:6px 11px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#e2e8f0;text-decoration:none;font-size:12px}
.navbtn:hover{background:#334155}
.card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:20px}
.desc{margin:0 0 14px;font-size:13px;color:#94a3b8;line-height:1.6}
.filebox{width:100%;padding:12px;border-radius:8px;border:1px dashed #475569;background:#0f172a;color:#e2e8f0;font-size:13px;margin-bottom:14px}
.btn{width:100%;padding:11px;border:0;border-radius:8px;background:#0284c7;color:#fff;font-size:14px;font-weight:600;cursor:pointer}
.btn:hover{background:#0369a1}
.btn:disabled{opacity:.55;cursor:not-allowed}
.prog{display:none;margin-top:14px;background:#0f172a;border:1px solid #334155;border-radius:8px;overflow:hidden;height:22px;position:relative}
.bar{height:100%;width:0%;background:#0284c7;transition:width .15s}
.pct{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;font-size:12px;font-weight:600}
.msg{margin-top:14px;padding:10px 12px;border-radius:8px;font-size:13px;display:none}
.ok{background:#14532d;color:#86efac}
.err{background:#7f1d1d;color:#fecaca}
</style>
</head>
<body>
<div class="wrap">
  <div class="top">
    <h1>OTA 韌體更新</h1>
    <div class="nav">
      <a class="navbtn" href="/">返回控制台</a>
      <a class="navbtn" href="/logout">登出</a>
    </div>
  </div>
  <div class="card">
    <p class="desc">請選擇編譯完成的韌體檔案（<code>netclock_jjy.ino.bin</code>）進行無線更新。更新期間請勿斷電，完成後裝置將自動重新啟動並保留所有 Wi-Fi、NTP 與時區設定。</p>
    <form id="upForm" onsubmit="doUpload(event)">
      <input class="filebox" id="fw" type="file" name="firmware" accept=".bin" required>
      <button class="btn" id="upBtn" type="submit">開始上傳並更新韌體</button>
    </form>
    <div class="prog" id="prog"><div class="bar" id="bar"></div><div class="pct" id="pct">0%</div></div>
    <div class="msg" id="msg"></div>
  </div>
</div>
<script>
let csrfToken='';
function showMsg(txt,isOk){const m=document.getElementById('msg');m.textContent=txt;m.className='msg '+(isOk?'ok':'err');m.style.display='block';}
async function loadCsrf(){
  try{
    const r=await fetch('/api/csrf');
    if(r.status===401){location.href='/login';return false;}
    const d=await r.json();
    csrfToken=d.csrf||'';
    return csrfToken.length>0;
  }catch(e){return false;}
}
loadCsrf();
async function doUpload(ev){
  ev.preventDefault();
  const f=document.getElementById('fw').files[0];
  if(!f)return;
  if(!csrfToken && !(await loadCsrf())){showMsg('無法取得驗證權杖，請重新整理或重新登入',false);return;}
  const btn=document.getElementById('upBtn');
  const prog=document.getElementById('prog'),bar=document.getElementById('bar'),pct=document.getElementById('pct');
  btn.disabled=true;
  prog.style.display='block';
  bar.style.width='0%';pct.textContent='0%';
  document.getElementById('msg').style.display='none';

  const fd=new FormData();
  fd.append('firmware',f);
  const xhr=new XMLHttpRequest();
  xhr.open('POST','/update',true);
  xhr.setRequestHeader('X-CSRF-Token',csrfToken);
  xhr.upload.onprogress=e=>{
    if(e.lengthComputable){
      const p=Math.round((e.loaded/e.total)*100);
      bar.style.width=p+'%';pct.textContent=p+'%';
    }
  };
  xhr.onload=()=>{
    if(xhr.status===401){location.href='/login';return;}
    try{
      const res=JSON.parse(xhr.responseText);
      if(xhr.status===200&&res.ok){
        bar.style.width='100%';pct.textContent='100%';
        let sec=8;
        showMsg(`韌體更新成功！裝置重啟中，將於 ${sec} 秒後自動返回控制台...`,true);
        const tm=setInterval(()=>{
          sec--;
          if(sec<=0){clearInterval(tm);location.href='/';}
          else showMsg(`韌體更新成功！裝置重啟中，將於 ${sec} 秒後自動返回控制台...`,true);
        },1000);
      }else{
        btn.disabled=false;
        showMsg('更新失敗：'+(res.error||'未知錯誤'),false);
      }
    }catch(e){
      btn.disabled=false;
      showMsg('更新回應解析失敗',false);
    }
  };
  xhr.onerror=()=>{btn.disabled=false;showMsg('網路連線中斷，請確認裝置狀態後重試',false);};
  xhr.send(fd);
}
</script>
</body>
</html>)HTML";

static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NTP 電波對時轉換器 控制台</title>
<style>
*{box-sizing:border-box}
body{margin:0;background:#0f172a;color:#e2e8f0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"Noto Sans TC",sans-serif;font-size:14px;line-height:1.5}
.wrap{max-width:960px;margin:0 auto;padding:16px}
.top{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:12px;margin-bottom:16px;padding:14px 16px;background:#1e293b;border:1px solid #334155;border-radius:12px}
.brand h1{margin:0;font-size:18px;color:#38bdf8}
.brand .sub{font-size:12px;color:#94a3b8}
.clock{font-size:24px;font-weight:700;font-variant-numeric:tabular-nums;color:#f8fafc}
.badges{display:flex;flex-wrap:wrap;gap:6px;align-items:center}
.badge{padding:3px 9px;border-radius:999px;font-size:12px;font-weight:600;background:#334155;color:#cbd5e1}
.b-ok{background:#14532d;color:#86efac}
.b-warn{background:#78350f;color:#fde68a}
.b-tx{background:#0c4a6e;color:#7dd3fc}
.navbtn{padding:6px 11px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#e2e8f0;text-decoration:none;font-size:12px;cursor:pointer}
.navbtn:hover{background:#334155}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:12px;margin-bottom:12px}
.card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:16px;margin-bottom:12px}
.card h2{margin:0 0 10px;font-size:15px;color:#93c5fd;display:flex;justify-content:space-between;align-items:center}
.kpi{font-size:26px;font-weight:700;color:#f8fafc;margin-bottom:4px}
.kv{display:flex;justify-content:space-between;padding:4px 0;border-bottom:1px solid #293548;font-size:13px}
.kv:last-child{border-bottom:0}
.k{color:#94a3b8}
.v{color:#f1f5f9;font-weight:500;text-align:right;word-break:break-all}
.bits{display:grid;grid-template-columns:repeat(15,1fr);gap:4px;margin-top:8px}
@media(max-width:600px){.bits{grid-template-columns:repeat(10,1fr)}}
.bit{padding:4px 2px;border-radius:5px;text-align:center;font-size:11px;font-weight:600;background:#0f172a;border:1px solid #334155;color:#94a3b8}
.bit-m{background:#4c1d95;color:#e9d5ff;border-color:#7c3aed}
.bit-1{background:#065f46;color:#a7f3d0;border-color:#059669}
.bit-2{background:#1d4ed8;color:#bfdbfe;border-color:#3b82f6}
.bit-3{background:#b45309;color:#fde68a;border-color:#f59e0b}
.bit-0{background:#1e293b;color:#94a3b8}
.bit-now{outline:2px solid #facc15;transform:scale(1.06)}
.actions{display:flex;flex-wrap:wrap;gap:8px}
.btn{padding:8px 14px;border:0;border-radius:8px;background:#0284c7;color:#fff;font-size:13px;font-weight:600;cursor:pointer}
.btn:hover{background:#0369a1}
.btn-sec{background:#334155;color:#e2e8f0}
.btn-sec:hover{background:#475569}
.btn-warn{background:#b45309}
.btn-danger{background:#b91c1c}
form .row{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:10px;margin-bottom:10px}
label{display:block;font-size:12px;color:#94a3b8;margin-bottom:4px}
input,select{width:100%;padding:8px 10px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#f8fafc;font-size:13px}
.chk{display:flex;align-items:center;gap:8px;padding:7px 10px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#e2e8f0;font-size:13px;margin:0;cursor:pointer}
.chk input{width:16px;height:16px;margin:0;accent-color:#0284c7;flex:0 0 auto}
table{width:100%;border-collapse:collapse;font-size:12px}
th,td{padding:6px 8px;border-bottom:1px solid #334155;text-align:left}
th{color:#94a3b8}
.toast{position:fixed;bottom:16px;right:16px;padding:10px 16px;border-radius:8px;background:#0284c7;color:#fff;font-size:13px;display:none;z-index:99;box-shadow:0 6px 20px rgba(0,0,0,.4)}
.scan-list{display:flex;flex-wrap:wrap;gap:6px;margin:6px 0 10px}
.scan-chip{padding:4px 9px;border-radius:999px;background:#0f172a;border:1px solid #475569;color:#cbd5e1;font-size:12px;cursor:pointer}
.scan-chip:hover{border-color:#38bdf8;color:#38bdf8}
</style>
</head>
<body>
<div class="wrap">
  <div class="top">
    <div class="brand">
      <h1>NTP 電波對時轉換器 <span style="font-size:12px;color:#94a3b8;font-weight:400">(NTP to Radio Time Sync)</span></h1>
      <div class="sub" id="netInfo">載入中...</div>
    </div>
    <div class="clock" id="clockStr">--:--:--</div>
    <div class="badges">
      <span class="badge" id="bWifi">Wi-Fi</span>
      <span class="badge" id="bNtp">NTP</span>
      <span class="badge" id="bPon">PON</span>
      <span class="badge" id="bTx">TX</span>
      <a class="navbtn" href="/update">OTA 更新</a>
      <a class="navbtn" href="/logout">登出</a>
    </div>
  </div>
  <div id="defWarn" style="display:none;margin-bottom:12px;padding:10px 14px;border-radius:10px;background:#78350f;color:#fde68a;border:1px solid #d97706;font-size:13px">⚠ 目前仍在使用預設帳號密碼（admin / admin），建議於下方「系統設定 → 網頁登入帳密」修改密碼。</div>

  <div class="grid">
    <div class="card">
      <h2>NTP 網路對時成功率</h2>
      <div class="kpi" id="ntpRate">--%</div>
      <div class="kv"><span class="k">成功 / 總次數</span><span class="v" id="ntpCnt">0 / 0</span></div>
      <div class="kv"><span class="k">目前伺服器</span><span class="v" id="ntpSrv">-</span></div>
      <div class="kv"><span class="k">延遲 / 上次同步</span><span class="v" id="ntpSync">-</span></div>
      <div class="kv"><span class="k">狀態訊息</span><span class="v" id="ntpErr">-</span></div>
    </div>

    <div class="card">
      <h2>電波編碼成功率</h2>
      <div class="kpi" id="jjyRate">--%</div>
      <div class="kv"><span class="k">完整訊框 / 失敗</span><span class="v" id="jjyCnt">0 / 0</span></div>
      <div class="kv"><span class="k">已發射總秒數</span><span class="v" id="jjySec">0 s</span></div>
      <div class="kv"><span class="k">時序異常次數</span><span class="v" id="jjyErr">0</span></div>
      <div class="kv"><span class="k">剩餘記憶體 / 運行</span><span class="v" id="sysInfo">-</span></div>
    </div>

    <div class="card">
      <h2>翻頁鐘 PON 對時統計</h2>
      <div class="kpi" id="ponRate">--%</div>
      <div class="kv"><span class="k">推測成功 / 總觸發</span><span class="v" id="ponCnt">0 / 0</span></div>
      <div class="kv"><span class="k">PON 腳位 (GPIO3)</span><span class="v" id="ponPin">-</span></div>
      <div class="kv"><span class="k">TCON 腳位 (GPIO1)</span><span class="v" id="tconPin">-</span></div>
      <div class="kv"><span class="k">省電 / 發射功率</span><span class="v" id="pwrInfo">-</span></div>
      <div class="kv"><span class="k">休眠倒數 / 強制發射</span><span class="v" id="forceInfo">關閉</span></div>
    </div>
  </div>

  <div class="card">
    <h2>即時 60 秒電波時碼訊框 <span style="display:flex;gap:6px;align-items:center;flex-wrap:wrap"><span id="fmtBadge" class="badge b-tx">-</span><span id="jjyTimeBadge" class="badge">編碼時間: --</span><span id="secBadge" class="badge">秒: --</span></span></h2>
    <div id="legendTxt" style="font-size:12px;color:#94a3b8">載入圖例中...</div>
    <div class="bits" id="bitsGrid"></div>
  </div>

  <div class="card">
    <h2>快速操作</h2>
    <div class="actions">
      <button class="btn" onclick="postAct('/api/ntp_sync','已送出 NTP 同步請求')">立即同步 NTP</button>
      <button class="btn btn-warn" id="btnForce" onclick="toggleForceTx()">啟動強制發射 10 分鐘</button>
      <button class="btn btn-sec" onclick="postAct('/api/reset_stats','統計數據已歸零（保留 PON 接收紀錄）')">清除統計</button>
      <button class="btn btn-sec" onclick="if(confirm('確定重啟裝置？'))postAct('/api/reboot','裝置重啟中...')">重啟 ESP-01S</button>
      <button class="btn btn-danger" onclick="if(confirm('確定還原出廠預設值（將清除 Wi-Fi 與帳密設定）？'))postAct('/api/factory_reset','已還原預設值並重啟...')">還原預設值</button>
    </div>
  </div>

  <div class="card">
    <h2>PON 翻頁鐘接收紀錄 (最近 8 次)</h2>
    <table>
      <thead><tr><th>開始時間</th><th>持續秒數</th><th>完整電波訊框</th><th>結果</th></tr></thead>
      <tbody id="ponTable"><tr><td colspan="4">尚無紀錄</td></tr></tbody>
    </table>
  </div>

  <div class="card">
    <h2>系統設定</h2>
    <form id="cfgForm" onsubmit="saveCfg(event)">
      <div style="margin-bottom:8px;display:flex;align-items:center;gap:8px;flex-wrap:wrap">
        <strong style="color:#cbd5e1">Wi-Fi 設定</strong>
        <button type="button" class="btn btn-sec" style="padding:4px 10px;font-size:12px" onclick="scanWifi()">掃描附近 Wi-Fi</button>
      </div>
      <div id="scanList" class="scan-list"></div>
      <div class="row">
        <div><label>Wi-Fi SSID (留空則僅開熱點)</label><input id="wifiSsid" name="wifiSsid" maxlength="32"></div>
        <div><label>Wi-Fi 密碼 (留空保留原密碼)</label><input id="wifiPass" name="wifiPass" type="password" maxlength="64" placeholder="若不修改請留空"></div>
      </div>

      <div style="margin:10px 0 6px"><strong style="color:#cbd5e1">NTP 與時區設定</strong></div>
      <div class="row">
        <div><label>主要 NTP 伺服器</label><input id="ntp1" name="ntpServer1" maxlength="64" required></div>
        <div><label>備援 NTP 伺服器 2</label><input id="ntp2" name="ntpServer2" maxlength="64"></div>
        <div><label>備援 NTP 伺服器 3</label><input id="ntp3" name="ntpServer3" maxlength="64"></div>
      </div>
      <div class="row">
        <div><label>NTP 時區 (網頁與紀錄顯示)</label>
          <select id="ntpTz" name="ntpTzHours"></select>
        </div>
        <div><label>電波鐘時區 (送入時碼編碼)</label>
          <select id="jjyTz" name="jjyTzHours"></select>
        </div>
        <div><label>NTP 自動同步週期 (分鐘, 5~1440)</label><input id="ntpInt" name="ntpIntervalMin" type="number" min="5" max="1440" required></div>
      </div>

      <div style="margin:10px 0 6px"><strong style="color:#cbd5e1">電波格式與硬體接腳</strong></div>
      <div class="row">
        <div><label>電波校時格式</label>
          <select id="radioFmt" name="radioFormat">
            <option value="0">日本 JJY60 (60 kHz)</option>
            <option value="1">日本 JJY40 (40 kHz)</option>
            <option value="2">中國 BPC (68.5 kHz)</option>
            <option value="3">北美 WWVB (60 kHz)</option>
            <option value="4">歐洲 DCF77 (77.5 kHz)</option>
            <option value="5">歐洲 MSF (60 kHz)</option>
          </select>
        </div>
        <div><label>TCON 輸出極性 (GPIO1 / TX)</label>
          <select id="tconInv" name="tconInverted">
            <option value="1">反相 TCON (低電位脈衝 - 預設)</option>
            <option value="0">正相 TCO (高電位脈衝)</option>
          </select>
        </div>
        <div><label>PON 觸發模式 (GPIO3 / RX)</label>
          <select id="ponMode" name="ponMode">
            <option value="0">低電位觸發 (LOW=開始對時 - 預設)</option>
            <option value="1">高電位觸發 (HIGH=開始對時)</option>
            <option value="2">持續發射 (忽略 PON 腳位)</option>
          </select>
        </div>
      </div>

      <div style="margin:10px 0 6px"><strong style="color:#cbd5e1">省電與休眠設定 (可自由勾選搭配)</strong></div>
      <div class="row">
        <label class="chk"><input type="checkbox" id="pwrLightSleep" name="pwrLightSleep" value="1"> 啟用 Wi-Fi Light Sleep</label>
        <label class="chk"><input type="checkbox" id="pwrLowTx" name="pwrLowTx" value="1"> 待機降低發射功率 (斷線自動微升)</label>
        <label class="chk"><input type="checkbox" id="pwrIdleSleep" name="pwrIdleSleep" value="1"> PON 待機逾時關閉網路休眠 (GPIO3 喚醒)</label>
        <label class="chk"><input type="checkbox" id="pwrTxWifiOff" name="pwrTxWifiOff" value="1"> 抓完 NTP 關閉 Wi-Fi 發射電波 (校時省電 80%)</label>
      </div>
      <div class="row">
        <div><label>待機幾分鐘後進入休眠 (2~30 分鐘)</label><input id="sleepMin" name="sleepIdleMin" type="number" min="2" max="30" required></div>
        <div><label>待機初始發射功率 (dBm, 4~20)</label><input id="lowDbm" name="lowTxPowerDbm" type="number" min="4" max="20" required></div>
      </div>

      <div style="margin:10px 0 6px"><strong style="color:#cbd5e1">網頁登入帳密</strong></div>
      <div class="row">
        <div><label>登入帳號</label><input id="webUser" name="webUser" maxlength="24" required></div>
        <div><label>新登入密碼 (留空保留原密碼)</label><input id="webPass" name="webPass" type="password" maxlength="32" placeholder="若不修改請留空"></div>
      </div>

      <button type="submit" class="btn">儲存設定並套用</button>
    </form>
  </div>
</div>
<div id="toast" class="toast"></div>
<script>
let cfgLoaded=false, forceOn=false, csrfToken='';
const g=id=>document.getElementById(id);
function toast(msg){const t=g('toast');t.textContent=msg;t.style.display='block';clearTimeout(window._tt);window._tt=setTimeout(()=>t.style.display='none',3000);}
function initGrid(){
  let th='';
  for(let z=14;z>=-12;z--){
    const lbl=z===9?' (日本標準時間 JST)':z===8?' (台灣 / 中原標準時間)':z===0?' (UTC)':'';
    th+=`<option value="${z}">UTC${z>=0?'+':''}${z}${lbl}</option>`;
  }
  g('ntpTz').innerHTML=th;
  g('jjyTz').innerHTML=th;
  const gr=g('bitsGrid');let h='';
  for(let i=0;i<60;i++)h+=`<div class="bit" id="b${i}">${String(i).padStart(2,'0')}<br>-</div>`;
  gr.innerHTML=h;
}
async function fetchStatus(){
  try{
    const r=await fetch('/api/status');
    if(r.status===401){location.href='/login';return;}
    const d=await r.json();
    if(d.csrf)csrfToken=d.csrf;
    g('defWarn').style.display=d.isDefaultPass?'block':'none';
    g('clockStr').textContent=`${d.timeStr} (UTC${d.ntpTzHours>=0?'+':''}${d.ntpTzHours})`;
    g('netInfo').textContent=`模式:${d.wifiMode} | STA:${d.staIp||'-'} | AP:${d.apSsid} (${d.apIp||'-'}) | MAC:${d.mac}`;
    const bw=g('bWifi');bw.textContent=d.staConnected?`Wi-Fi ${d.rssi}dBm`:'AP 熱點模式';bw.className='badge '+(d.staConnected?'b-ok':'b-warn');
    const bn=g('bNtp');bn.textContent=d.ntpSynced?'NTP 已同步':'NTP 未同步';bn.className='badge '+(d.ntpSynced?'b-ok':'b-warn');
    const bp=g('bPon');bp.textContent=d.ponActive?'PON 請求中':'PON 待機';bp.className='badge '+(d.ponActive?'b-tx':'');
    const bt=g('bTx');bt.textContent=d.txActive?'電波發射中':'電波待機';bt.className='badge '+(d.txActive?'b-tx':'');

    g('ntpRate').textContent=d.ntp.rate+'%';
    g('ntpCnt').textContent=`${d.ntp.successes} / ${d.ntp.attempts}`;
    g('ntpSrv').textContent=d.ntp.activeServer||'-';
    g('ntpSync').textContent=`${d.ntp.rttMs} ms / ${d.ntp.lastSyncAgeSec>=0?d.ntp.lastSyncAgeSec+'s 前':'尚未'}`;
    g('ntpErr').textContent=d.ntp.lastError||'-';

    g('jjyRate').textContent=d.jjy.rate+'%';
    g('jjyCnt').textContent=`${d.jjy.framesComplete} / ${d.jjy.framesFailed}`;
    g('jjySec').textContent=d.jjy.totalSecondsEmitted+' s';
    g('jjyErr').textContent=d.jjy.timingErrors;
    g('sysInfo').textContent=`${Math.round(d.freeHeap/1024)} KB / ${Math.floor(d.uptimeSec/60)} 分`;

    g('ponRate').textContent=d.pon.rate+'%';
    g('ponCnt').textContent=`${d.pon.sessionsOk} / ${d.pon.sessionsTotal}`;
    g('ponPin').textContent=d.ponActive?'觸發中':'待機';
    g('tconPin').textContent=d.tconInverted?'反相 TCON':'正相 TCO';
    g('pwrInfo').textContent=`${d.powerState} / ${d.txPowerDbm} dBm (喚醒${d.sleepWakeCount}次)`;

    forceOn=d.forceTxRemainingSec>0;
    const sc=d.sleepCountdownSec;
    const scStr=sc>0?`${Math.floor(sc/60)}分${String(sc%60).padStart(2,'0')}秒`:'暫停';
    g('forceInfo').textContent=`${scStr} / ${forceOn?'剩'+d.forceTxRemainingSec+'s':'關'}`;
    g('btnForce').textContent=forceOn?'停止強制發射':'啟動強制發射 10 分鐘';

    g('fmtBadge').textContent=d.radioFormatName||'JJY60';
    g('jjyTimeBadge').textContent=`編碼: ${d.jjyTimeStr} (UTC${d.jjyTzHours>=0?'+':''}${d.jjyTzHours})`;
    g('secBadge').textContent='秒: '+String(d.currentSec).padStart(2,'0');
    const f=d.radioFormat;
    const leg=['紫=M(200ms) / 綠=1(500ms) / 灰=0(800ms)','紫=M(200ms) / 綠=1(500ms) / 灰=0(800ms)','紫=M(無脈衝) / 灰=00(100ms) / 綠=01(200ms) / 藍=10(300ms) / 橘=11(400ms)','紫=M(800ms) / 綠=1(500ms) / 灰=0(200ms)','紫=M(無脈衝) / 綠=1(200ms) / 灰=0(100ms)','紫=M(500ms) / 灰=00(100ms) / 綠=10(200ms) / 藍=01 / 橘=11(300ms)'];
    g('legendTxt').textContent=(leg[f]||leg[0])+'，黃框為目前秒數';
    const lbl=f===2?['00','01','M','10','11']:f===5?['00','10','M','01','11']:['0','1','M','2','3'];
    const cls=['bit-0','bit-1','bit-m','bit-2','bit-3'];
    for(let i=0;i<60;i++){
      const el=g('b'+i);const btVal=d.frame[i];
      el.className='bit '+(cls[btVal]||'bit-0')+(i===d.currentSec?' bit-now':'');
      el.innerHTML=`${String(i).padStart(2,'0')}<br>${lbl[btVal]||'-'}`;
    }

    const tb=g('ponTable');
    tb.textContent='';
    if(!d.pon.history||d.pon.history.length===0){
      const tr=document.createElement('tr'),td=document.createElement('td');
      td.colSpan=4;td.textContent='尚無紀錄';tr.appendChild(td);tb.appendChild(tr);
    }else{
      d.pon.history.forEach(x=>{
        const tr=document.createElement('tr');
        [x.timeStr,x.durationSec+'s',String(x.completeFrames),x.ok?'成功':'過短/逾時'].forEach(v=>{
          const td=document.createElement('td');td.textContent=v;tr.appendChild(td);
        });
        tb.appendChild(tr);
      });
    }

    if(!cfgLoaded){
      cfgLoaded=true;
      g('wifiSsid').value=d.cfg.wifiSsid;
      g('ntp1').value=d.cfg.ntpServer1;
      g('ntp2').value=d.cfg.ntpServer2;
      g('ntp3').value=d.cfg.ntpServer3;
      g('ntpTz').value=String(d.cfg.ntpTzHours);
      g('jjyTz').value=String(d.cfg.jjyTzHours);
      g('ntpInt').value=d.cfg.ntpIntervalMin;
      g('tconInv').value=String(d.cfg.tconInverted);
      g('ponMode').value=String(d.cfg.ponMode);
      g('radioFmt').value=String(d.cfg.radioFormat);
      g('pwrLightSleep').checked=!!d.cfg.pwrLightSleep;
      g('pwrLowTx').checked=!!d.cfg.pwrLowTx;
      g('pwrIdleSleep').checked=!!d.cfg.pwrIdleSleep;
      g('pwrTxWifiOff').checked=!!d.cfg.pwrTxWifiOff;
      g('sleepMin').value=d.cfg.sleepIdleMin;
      g('lowDbm').value=d.cfg.lowTxPowerDbm;
      g('webUser').value=d.cfg.webUser;
    }
  }catch(e){}
}
async function postAct(url,msg){
  const r=await fetch(url,{method:'POST',headers:{'X-CSRF-Token':csrfToken}});
  if(r.status===401){location.href='/login';return;}
  if(r.status===403){toast('驗證權杖過期，請重新整理頁面');return;}
  toast(msg);
  setTimeout(fetchStatus,300);
}
async function toggleForceTx(){
  const r=await fetch('/api/force_tx',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded','X-CSRF-Token':csrfToken},body:'enable='+(forceOn?'0':'1')});
  if(r.status===401){location.href='/login';return;}
  toast(forceOn?'已停止強制發射':'已啟動強制發射 10 分鐘');
  fetchStatus();
}
async function scanWifi(){
  const sl=g('scanList');
  sl.textContent='';
  const msg=document.createElement('span');msg.style.color='#94a3b8';msg.textContent='掃描中...';sl.appendChild(msg);
  const r=await fetch('/api/scan');
  if(r.status===401){location.href='/login';return;}
  const arr=await r.json();
  sl.textContent='';
  if(!arr.length){const e=document.createElement('span');e.style.color='#94a3b8';e.textContent='未發現網路';sl.appendChild(e);return;}
  arr.forEach(n=>{
    const chip=document.createElement('span');
    chip.className='scan-chip';
    chip.textContent=`${n.ssid} (${n.rssi}dBm${n.enc?' 🔒':''})`;
    chip.addEventListener('click',()=>{g('wifiSsid').value=n.ssid;});
    sl.appendChild(chip);
  });
}
async function saveCfg(ev){
  ev.preventDefault();
  const fd=new FormData(g('cfgForm'));
  const body=new URLSearchParams(fd).toString();
  const r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded','X-CSRF-Token':csrfToken},body});
  if(r.status===401){location.href='/login';return;}
  if(r.status===403){toast('驗證權杖過期，請重新整理頁面');return;}
  const res=await r.json();
  toast(res.message||'設定已儲存');
  g('wifiPass').value='';g('webPass').value='';
  cfgLoaded=false;
  setTimeout(fetchStatus,500);
}
initGrid();
fetchStatus();
setInterval(fetchStatus,1000);
</script>
</body>
</html>)HTML";

inline String jsonEscape(const char* s) {
  String out;
  if (!s) return out;
  while (*s) {
    char c = *s++;
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      out += "\\r";
    } else if ((uint8_t)c >= 0x20) {
      out += c;
    }
  }
  return out;
}

inline String formatEpochLocal(time_t epochUtc, int8_t tzHours) {
  if (epochUtc <= 0) return String("-");
  time_t local = epochUtc + (time_t)tzHours * 3600;
  struct tm tmVal;
  gmtime_r(&local, &tmVal);
  char buf[48];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
           (int)(tmVal.tm_year + 1900) % 10000,
           (int)(tmVal.tm_mon + 1) % 100,
           (int)tmVal.tm_mday % 100,
           (int)tmVal.tm_hour % 100,
           (int)tmVal.tm_min % 100,
           (int)tmVal.tm_sec % 100);
  return String(buf);
}

inline String formatRatePct(uint32_t ok, uint32_t total) {
  if (total == 0) return String("0.0");
  float pct = (100.0f * (float)ok) / (float)total;
  char buf[12];
  snprintf(buf, sizeof(buf), "%.1f", pct);
  return String(buf);
}

inline void addSecurityHeaders() {
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("Referrer-Policy", "no-referrer");
  server.sendHeader("Cache-Control", "no-store");
}

inline String extractSidCookie() {
  if (!server.hasHeader("Cookie")) return String();
  String cookie = server.header("Cookie");
  int start = 0;
  int len = cookie.length();
  while (start < len) {
    int semi = cookie.indexOf(';', start);
    if (semi < 0) semi = len;
    String part = cookie.substring(start, semi);
    part.trim();
    if (part.startsWith("sid=")) {
      String val = part.substring(4);
      val.trim();
      return val;
    }
    start = semi + 1;
  }
  return String();
}

inline int8_t findActiveSessionSlot() {
  String sid = extractSidCookie();
  if (sid.length() != 32) return -1;
  uint32_t now = millis();
  for (uint8_t i = 0; i < MAX_WEB_SESSIONS; ++i) {
    if (webSessions[i].active) {
      if ((uint32_t)(now - webSessions[i].lastSeenMs) > SESSION_IDLE_MS) {
        webSessions[i].active = false;
        continue;
      }
      if (constantTimeStrEquals(sid.c_str(), webSessions[i].token)) {
        webSessions[i].lastSeenMs = now;
        return (int8_t)i;
      }
    }
  }
  return -1;
}

inline bool isAuthenticated() {
  return findActiveSessionSlot() >= 0;
}

inline bool verifyCsrfHeader() {
  int8_t slot = findActiveSessionSlot();
  if (slot < 0 || !server.hasHeader("X-CSRF-Token")) return false;
  String hdr = server.header("X-CSRF-Token");
  return constantTimeStrEquals(hdr.c_str(), webSessions[slot].csrf);
}

inline String createSession() {
  uint32_t now = millis();
  uint8_t slot = 0;
  uint32_t oldestMs = 0xFFFFFFFFUL;
  for (uint8_t i = 0; i < MAX_WEB_SESSIONS; ++i) {
    if (!webSessions[i].active || (uint32_t)(now - webSessions[i].lastSeenMs) > SESSION_IDLE_MS) {
      slot = i;
      break;
    }
    if (webSessions[i].lastSeenMs < oldestMs) {
      oldestMs = webSessions[i].lastSeenMs;
      slot = i;
    }
  }

  uint32_t r1 = ESP.random();
  uint32_t r2 = ESP.random();
  uint32_t r3 = ESP.random();
  uint32_t r4 = ESP.random();
  snprintf(webSessions[slot].token, sizeof(webSessions[slot].token), "%08lX%08lX%08lX%08lX",
           (unsigned long)r1, (unsigned long)r2, (unsigned long)r3, (unsigned long)r4);
  uint32_t c1 = ESP.random();
  uint32_t c2 = ESP.random();
  snprintf(webSessions[slot].csrf, sizeof(webSessions[slot].csrf), "%08lX%08lX",
           (unsigned long)c1, (unsigned long)c2);
  webSessions[slot].lastSeenMs = now;
  webSessions[slot].active = true;
  return String(webSessions[slot].token);
}

inline void clearCurrentSession() {
  int8_t slot = findActiveSessionSlot();
  if (slot >= 0) {
    webSessions[slot].active = false;
  }
}

inline void revokeOtherSessions() {
  int8_t keep = findActiveSessionSlot();
  for (uint8_t i = 0; i < MAX_WEB_SESSIONS; ++i) {
    if ((int8_t)i != keep) {
      webSessions[i].active = false;
    }
  }
}

inline bool requireAuthHtml() {
  if (isAuthenticated()) return true;
  addSecurityHeaders();
  server.sendHeader("Location", "/login");
  server.send(302, "text/plain", "");
  return false;
}

inline bool requireAuthApi() {
  if (isAuthenticated()) return true;
  addSecurityHeaders();
  server.send(401, "application/json", "{\"error\":\"unauthorized\"}");
  return false;
}

inline bool requireCsrfApi() {
  if (!requireAuthApi()) return false;
  if (verifyCsrfHeader()) return true;
  addSecurityHeaders();
  server.send(403, "application/json", "{\"error\":\"invalid csrf token\"}");
  return false;
}

inline void handleLoginGet() {
  noteWebHttpActivity();
  if (isAuthenticated()) {
    addSecurityHeaders();
    server.sendHeader("Location", "/");
    server.send(302, "text/plain", "");
    return;
  }
  addSecurityHeaders();
  server.send_P(200, "text/html; charset=utf-8", LOGIN_HTML);
}

inline void handleLoginPost() {
  addSecurityHeaders();
  uint32_t now = millis();
  if (loginLockUntilMs != 0 && (int32_t)(now - loginLockUntilMs) < 0) {
    server.sendHeader("Location", "/login?err=2");
    server.send(302, "text/plain", "");
    return;
  }
  loginLockUntilMs = 0;

  String u = server.arg("username");
  String p = server.arg("password");
  if (u.length() <= 32 && p.length() <= 64 &&
      constantTimeStrEquals(u.c_str(), cfg.webUser) &&
      verifyWebPassword(cfg, p.c_str())) {
    loginFailCount = 0;
    loginLockUntilMs = 0;
    resetPowerIdleTimer();
    String tok = createSession();
    server.sendHeader("Set-Cookie", "sid=" + tok + "; Path=/; HttpOnly; SameSite=Strict");
    server.sendHeader("Location", "/");
    server.send(302, "text/plain", "");
  } else {
    loginFailCount++;
    if (loginFailCount >= MAX_LOGIN_FAILS) {
      loginLockUntilMs = now + LOGIN_LOCK_MS;
      loginFailCount = 0;
      server.sendHeader("Location", "/login?err=2");
    } else {
      server.sendHeader("Location", "/login?err=1");
    }
    server.send(302, "text/plain", "");
  }
}

inline void handleLogout() {
  clearCurrentSession();
  addSecurityHeaders();
  server.sendHeader("Set-Cookie", "sid=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
  server.sendHeader("Location", "/login");
  server.send(302, "text/plain", "");
}

inline void handleRoot() {
  if (!requireAuthHtml()) return;
  noteWebHttpActivity();
  addSecurityHeaders();
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

inline void handleApiCsrf() {
  int8_t slot = findActiveSessionSlot();
  if (slot < 0) {
    addSecurityHeaders();
    server.send(401, "application/json", "{\"error\":\"unauthorized\"}");
    return;
  }
  noteWebHttpActivity();
  addSecurityHeaders();
  server.send(200, "application/json", String("{\"csrf\":\"") + webSessions[slot].csrf + "\"}");
}

inline void handleApiStatus() {
  int8_t slot = findActiveSessionSlot();
  if (slot < 0) {
    addSecurityHeaders();
    server.send(401, "application/json", "{\"error\":\"unauthorized\"}");
    return;
  }
  noteWebHttpActivity();
  addSecurityHeaders();

  struct timeval tv;
  gettimeofday(&tv, nullptr);

  String timeStr = ntpStats.synced ? formatEpochLocal(tv.tv_sec, cfg.ntpTzHours) : String("尚未同步");
  String jjyTimeStr = ntpStats.synced ? formatEpochLocal(tv.tv_sec, cfg.jjyTzHours) : String("尚未同步");
  int32_t lastSyncAgeSec = -1;
  if (ntpStats.synced && ntpStats.lastSyncMillis > 0) {
    lastSyncAgeSec = (int32_t)((millis() - ntpStats.lastSyncMillis) / 1000UL);
  }

  bool staConnected = (WiFi.status() == WL_CONNECTED);
  const char* modeStr = (apActive && staConnected) ? "AP+STA" : (apActive ? "AP" : "STA");

  String json;
  json.reserve(2000);
  json += "{";
  json += "\"csrf\":\"" + String(webSessions[slot].csrf) + "\",";
  json += "\"isDefaultPass\":" + String(cfg.isDefaultPass ? "true" : "false") + ",";
  json += "\"timeStr\":\"" + timeStr + "\",";
  json += "\"jjyTimeStr\":\"" + jjyTimeStr + "\",";
  json += "\"ntpTzHours\":" + String((int)cfg.ntpTzHours) + ",";
  json += "\"jjyTzHours\":" + String((int)cfg.jjyTzHours) + ",";
  json += "\"ntpSynced\":" + String(ntpStats.synced ? "true" : "false") + ",";
  json += "\"wifiMode\":\"" + String(modeStr) + "\",";
  json += "\"staConnected\":" + String(staConnected ? "true" : "false") + ",";
  json += "\"wifiSsid\":\"" + jsonEscape(cfg.wifiSsid) + "\",";
  json += "\"apSsid\":\"" + jsonEscape(getApSsid().c_str()) + "\",";
  json += "\"staIp\":\"" + (staConnected ? WiFi.localIP().toString() : String("")) + "\",";
  json += "\"apIp\":\"" + (apActive ? WiFi.softAPIP().toString() : String("")) + "\",";
  json += "\"mac\":\"" + WiFi.macAddress() + "\",";
  json += "\"rssi\":" + String(staConnected ? WiFi.RSSI() : 0) + ",";
  json += "\"uptimeSec\":" + String(millis() / 1000UL) + ",";
  json += "\"freeHeap\":" + String(ESP.getFreeHeap()) + ",";
  json += "\"ponActive\":" + String(ponDebouncedActive ? "true" : "false") + ",";
  json += "\"ponRaw\":" + String(ponPinRawActive ? "true" : "false") + ",";
  json += "\"tconInverted\":" + String(cfg.tconInverted) + ",";
  json += "\"txActive\":" + String(txActiveNow ? "true" : "false") + ",";
  json += "\"radioFormat\":" + String((int)cfg.radioFormat) + ",";
  json += "\"radioFormatName\":\"" + String(radioFormatName(cfg.radioFormat)) + "\",";
  const char* pwrLabel = "全速常駐";
  if (ponDebouncedActive || isForceTxActive() || cfg.ponMode == PON_ALWAYS_ON || apActive || otaInProgress) {
    pwrLabel = "全速校時";
  } else if (wifiInLightSleep) {
    pwrLabel = "LightSleep";
  } else if (cfg.powerFlags != 0) {
    pwrLabel = (cfg.powerFlags & PWR_FLAG_LOW_TX) ? "降功率待機" : "待命休眠";
  }
  json += "\"powerState\":\"" + String(pwrLabel) + "\",";
  json += "\"txPowerDbm\":" + String(currentTxPowerDbm, 1) + ",";
  json += "\"sleepCountdownSec\":" + String(getSleepCountdownSec()) + ",";
  json += "\"sleepWakeCount\":" + String(sleepWakeCount) + ",";
  json += "\"forceTxRemainingSec\":" + String(getForceTxRemainingSec()) + ",";
  json += "\"currentSec\":" + String((int)currentSecInFrame) + ",";

  json += "\"frame\":[";
  for (uint8_t i = 0; i < 60; ++i) {
    if (i > 0) json += ",";
    json += String((int)currentFrame[i]);
  }
  json += "],";

  json += "\"ntp\":{";
  json += "\"attempts\":" + String(ntpStats.attempts) + ",";
  json += "\"successes\":" + String(ntpStats.successes) + ",";
  json += "\"failures\":" + String(ntpStats.failures) + ",";
  json += "\"rate\":\"" + formatRatePct(ntpStats.successes, ntpStats.attempts) + "\",";
  json += "\"activeServer\":\"" + jsonEscape(ntpStats.activeServer) + "\",";
  json += "\"rttMs\":" + String(ntpStats.lastRttMs) + ",";
  json += "\"lastSyncAgeSec\":" + String(lastSyncAgeSec) + ",";
  json += "\"lastError\":\"" + jsonEscape(ntpStats.lastError) + "\"";
  json += "},";

  uint32_t jjyTotal = jjyStats.framesComplete + jjyStats.framesFailed;
  json += "\"jjy\":{";
  json += "\"framesComplete\":" + String(jjyStats.framesComplete) + ",";
  json += "\"framesFailed\":" + String(jjyStats.framesFailed) + ",";
  json += "\"rate\":\"" + formatRatePct(jjyStats.framesComplete, jjyTotal) + "\",";
  json += "\"totalSecondsEmitted\":" + String(jjyStats.totalSecondsEmitted) + ",";
  json += "\"timingErrors\":" + String(jjyStats.timingErrors);
  json += "},";

  json += "\"pon\":{";
  json += "\"sessionsTotal\":" + String(jjyStats.ponSessionsTotal) + ",";
  json += "\"sessionsOk\":" + String(jjyStats.ponSessionsOk) + ",";
  json += "\"rate\":\"" + formatRatePct(jjyStats.ponSessionsOk, jjyStats.ponSessionsTotal) + "\",";
  json += "\"history\":[";
  bool firstRec = true;
  for (uint8_t i = 0; i < MAX_PON_SESSIONS; ++i) {
    uint8_t idx = (ponHistoryHead + MAX_PON_SESSIONS - 1 - i) % MAX_PON_SESSIONS;
    if (!ponHistory[idx].valid) continue;
    if (!firstRec) json += ",";
    firstRec = false;
    json += "{";
    json += "\"timeStr\":\"" + formatEpochLocal(ponHistory[idx].startEpoch, cfg.ntpTzHours) + "\",";
    json += "\"durationSec\":" + String(ponHistory[idx].durationSec) + ",";
    json += "\"completeFrames\":" + String(ponHistory[idx].completeFrames) + ",";
    json += "\"ok\":" + String(ponHistory[idx].ok ? "true" : "false");
    json += "}";
  }
  json += "]},";

  json += "\"cfg\":{";
  json += "\"wifiSsid\":\"" + jsonEscape(cfg.wifiSsid) + "\",";
  json += "\"hasWifiPass\":" + String(strlen(cfg.wifiPass) > 0 ? "true" : "false") + ",";
  json += "\"webUser\":\"" + jsonEscape(cfg.webUser) + "\",";
  json += "\"ntpServer1\":\"" + jsonEscape(cfg.ntpServer1) + "\",";
  json += "\"ntpServer2\":\"" + jsonEscape(cfg.ntpServer2) + "\",";
  json += "\"ntpServer3\":\"" + jsonEscape(cfg.ntpServer3) + "\",";
  json += "\"ntpTzHours\":" + String((int)cfg.ntpTzHours) + ",";
  json += "\"jjyTzHours\":" + String((int)cfg.jjyTzHours) + ",";
  json += "\"ntpIntervalMin\":" + String(cfg.ntpIntervalMin) + ",";
  json += "\"tconInverted\":" + String(cfg.tconInverted) + ",";
  json += "\"ponMode\":" + String(cfg.ponMode) + ",";
  json += "\"radioFormat\":" + String((int)cfg.radioFormat) + ",";
  json += "\"pwrLightSleep\":" + String((cfg.powerFlags & PWR_FLAG_LIGHT_SLEEP) ? "true" : "false") + ",";
  json += "\"pwrLowTx\":" + String((cfg.powerFlags & PWR_FLAG_LOW_TX) ? "true" : "false") + ",";
  json += "\"pwrIdleSleep\":" + String((cfg.powerFlags & PWR_FLAG_IDLE_SLEEP) ? "true" : "false") + ",";
  json += "\"pwrTxWifiOff\":" + String((cfg.powerFlags & PWR_FLAG_TX_WIFI_OFF) ? "true" : "false") + ",";
  json += "\"sleepIdleMin\":" + String(cfg.sleepIdleMin) + ",";
  json += "\"lowTxPowerDbm\":" + String(cfg.lowTxPowerDbm);
  json += "}";

  json += "}";
  server.client().setNoDelay(true);
  server.send(200, "application/json", json);
}

inline void handleApiScan() {
  if (!requireAuthApi()) return;
  noteWebHttpActivity();
  addSecurityHeaders();
  int n = WiFi.scanNetworks(false, false);
  String json = "[";
  bool first = true;
  for (int i = 0; i < n; ++i) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;
    // Deduplicate stronger APs
    bool dup = false;
    for (int j = 0; j < i; ++j) {
      if (WiFi.SSID(j) == ssid && WiFi.RSSI(j) >= WiFi.RSSI(i)) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    if (!first) json += ",";
    first = false;
    json += "{\"ssid\":\"" + jsonEscape(ssid.c_str()) + "\",";
    json += "\"rssi\":" + String(WiFi.RSSI(i)) + ",";
    json += "\"enc\":" + String(WiFi.encryptionType(i) != ENC_TYPE_NONE ? "true" : "false") + "}";
  }
  json += "]";
  WiFi.scanDelete();
  server.send(200, "application/json", json);
}

inline void handleApiConfig() {
  if (!requireCsrfApi()) return;
  noteWebHttpActivity();
  addSecurityHeaders();

  String oldSsid = cfg.wifiSsid;
  String oldPass = cfg.wifiPass;
  bool authChanged = false;

  if (server.hasArg("wifiSsid")) {
    String s = server.arg("wifiSsid");
    s.trim();
    strlcpy(cfg.wifiSsid, s.c_str(), sizeof(cfg.wifiSsid));
  }
  if (server.hasArg("wifiPass")) {
    String p = server.arg("wifiPass");
    if (p.length() > 0 || strlen(cfg.wifiSsid) == 0) {
      strlcpy(cfg.wifiPass, p.c_str(), sizeof(cfg.wifiPass));
    }
  }
  if (server.hasArg("ntpServer1")) {
    String s = server.arg("ntpServer1");
    s.trim();
    strlcpy(cfg.ntpServer1, s.c_str(), sizeof(cfg.ntpServer1));
  }
  if (server.hasArg("ntpServer2")) {
    String s = server.arg("ntpServer2");
    s.trim();
    strlcpy(cfg.ntpServer2, s.c_str(), sizeof(cfg.ntpServer2));
  }
  if (server.hasArg("ntpServer3")) {
    String s = server.arg("ntpServer3");
    s.trim();
    strlcpy(cfg.ntpServer3, s.c_str(), sizeof(cfg.ntpServer3));
  }
  if (server.hasArg("ntpTzHours")) {
    cfg.ntpTzHours = (int8_t)server.arg("ntpTzHours").toInt();
  }
  if (server.hasArg("jjyTzHours")) {
    cfg.jjyTzHours = (int8_t)server.arg("jjyTzHours").toInt();
  }
  if (server.hasArg("ntpIntervalMin")) {
    cfg.ntpIntervalMin = (uint16_t)server.arg("ntpIntervalMin").toInt();
  }
  if (server.hasArg("tconInverted")) {
    cfg.tconInverted = (uint8_t)server.arg("tconInverted").toInt();
  }
  if (server.hasArg("ponMode")) {
    cfg.ponMode = (uint8_t)server.arg("ponMode").toInt();
  }
  if (server.hasArg("radioFormat")) {
    cfg.radioFormat = (uint8_t)server.arg("radioFormat").toInt();
  }
  uint8_t newFlags = 0;
  if (server.hasArg("pwrLightSleep")) newFlags |= PWR_FLAG_LIGHT_SLEEP;
  if (server.hasArg("pwrLowTx"))      newFlags |= PWR_FLAG_LOW_TX;
  if (server.hasArg("pwrIdleSleep"))  newFlags |= PWR_FLAG_IDLE_SLEEP;
  if (server.hasArg("pwrTxWifiOff"))  newFlags |= PWR_FLAG_TX_WIFI_OFF;
  cfg.powerFlags = newFlags;
  if (server.hasArg("sleepIdleMin")) {
    cfg.sleepIdleMin = (uint16_t)server.arg("sleepIdleMin").toInt();
  }
  if (server.hasArg("lowTxPowerDbm")) {
    cfg.lowTxPowerDbm = (uint8_t)server.arg("lowTxPowerDbm").toInt();
  }
  if (server.hasArg("webUser")) {
    String u = server.arg("webUser");
    u.trim();
    if (u.length() > 0 && !u.equals(cfg.webUser)) {
      strlcpy(cfg.webUser, u.c_str(), sizeof(cfg.webUser));
      authChanged = true;
    }
  }
  if (server.hasArg("webPass")) {
    String p = server.arg("webPass");
    if (p.length() > 0) {
      setWebPassword(cfg, p.c_str());
      authChanged = true;
    }
  }

  saveConfig();
  if (authChanged) {
    revokeOtherSessions();
  }
  jjyInvalidateFrame();
  resetAdaptiveTxPower();
  resetPowerIdleTimer();

  bool wifiChanged = !oldSsid.equals(cfg.wifiSsid) || !oldPass.equals(cfg.wifiPass);
  if (wifiChanged) {
    requestWifiReconnect();
    server.send(200, "application/json", "{\"ok\":true,\"message\":\"設定已儲存，正在重新連線 Wi-Fi...\"}");
  } else {
    triggerManualSync();
    server.send(200, "application/json", "{\"ok\":true,\"message\":\"設定已儲存並立即套用\"}");
  }
}

inline void handleApiNtpSync() {
  if (!requireCsrfApi()) return;
  addSecurityHeaders();
  resetPowerIdleTimer();
  triggerManualSync();
  server.send(200, "application/json", "{\"ok\":true}");
}

inline void handleApiForceTx() {
  if (!requireCsrfApi()) return;
  addSecurityHeaders();
  resetPowerIdleTimer();
  bool en = server.arg("enable") == "1";
  setForceTx(en, 600);
  server.send(200, "application/json", "{\"ok\":true}");
}

inline void handleApiResetStats() {
  if (!requireCsrfApi()) return;
  addSecurityHeaders();
  ntpResetStats();
  jjyResetStats();
  markStatsDirty();
  saveStatsNow();
  server.send(200, "application/json", "{\"ok\":true}");
}

inline void handleApiReboot() {
  if (!requireCsrfApi()) return;
  addSecurityHeaders();
  saveStatsNow();
  scheduledRebootMs = millis() + 400;
  server.send(200, "application/json", "{\"ok\":true}");
}

inline void handleApiFactoryReset() {
  if (!requireCsrfApi()) return;
  addSecurityHeaders();
  resetConfig();
  scheduledRebootMs = millis() + 400;
  server.send(200, "application/json", "{\"ok\":true}");
}

inline void handleOtaGet() {
  if (!requireAuthHtml()) return;
  noteWebHttpActivity();
  addSecurityHeaders();
  resetPowerIdleTimer();
  server.send_P(200, "text/html; charset=utf-8", UPDATE_HTML);
}

inline void handleOtaUpload() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    otaAuthorized = isAuthenticated();
    otaCsrfValid = otaAuthorized && verifyCsrfHeader();
    otaRejectedBusy = false;
    otaStartedHere = false;
    otaError = "";
    if (!otaAuthorized) {
      otaError = "unauthorized";
      return;
    }
    if (!otaCsrfValid) {
      otaError = "invalid csrf token";
      return;
    }
    if (otaInProgress) {
      otaRejectedBusy = true;
      otaError = "OTA 更新正在進行中";
      return;
    }
    otaInProgress = true;
    otaStartedHere = true;
    resetPowerIdleTimer();
    jjyPauseForOta();
    WiFiUDP::stopAll();
    uint32_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(maxSketchSpace, U_FLASH)) {
      otaError = Update.getErrorString();
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!otaStartedHere || otaError.length() > 0) return;
    if (upload.totalSize == 0 && upload.currentSize > 0 && upload.buf[0] != 0xE9) {
      otaError = "無效的 ESP8266 韌體檔（標頭錯誤）";
      return;
    }
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      otaError = Update.getErrorString();
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!otaStartedHere) return;
    if (otaError.length() == 0) {
      if (!Update.end(true)) {
        otaError = Update.getErrorString();
      }
    } else {
      Update.end();
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (!otaStartedHere) return;
    otaInProgress = false;
    otaStartedHere = false;
    Update.end();
    if (otaError.length() == 0) {
      otaError = "上傳已中斷";
    }
    jjyResumeAfterOta();
  }
}

inline void handleOtaPostDone() {
  addSecurityHeaders();
  if (!otaAuthorized) {
    server.send(401, "application/json", "{\"error\":\"unauthorized\"}");
    return;
  }
  if (!otaCsrfValid) {
    server.send(403, "application/json", "{\"error\":\"invalid csrf token\"}");
    return;
  }
  if (otaRejectedBusy) {
    server.send(409, "application/json", "{\"ok\":false,\"error\":\"OTA 更新正在進行中\"}");
    return;
  }
  if (otaStartedHere) {
    otaInProgress = false;
    otaStartedHere = false;
  }
  server.sendHeader("Connection", "close");
  if (otaError.length() == 0 && !Update.hasError()) {
    saveStatsNow();
    scheduledRebootMs = millis() + 500;
    server.send(200, "application/json", "{\"ok\":true}");
  } else {
    jjyResumeAfterOta();
    String msg = (otaError.length() > 0) ? otaError : Update.getErrorString();
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"" + jsonEscape(msg.c_str()) + "\"}");
  }
}

inline void handleCaptiveOrNotFound() {
  if (apActive) {
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "Not Found");
}

inline void webInit() {
  memset(webSessions, 0, sizeof(webSessions));
  server.collectHeaders("Cookie", "X-CSRF-Token");

  server.on("/login", HTTP_GET, handleLoginGet);
  server.on("/login", HTTP_POST, handleLoginPost);
  server.on("/logout", HTTP_GET, handleLogout);
  server.on("/", HTTP_GET, handleRoot);

  server.on("/api/csrf", HTTP_GET, handleApiCsrf);
  server.on("/api/status", HTTP_GET, handleApiStatus);
  server.on("/api/scan", HTTP_GET, handleApiScan);
  server.on("/api/config", HTTP_POST, handleApiConfig);
  server.on("/api/ntp_sync", HTTP_POST, handleApiNtpSync);
  server.on("/api/force_tx", HTTP_POST, handleApiForceTx);
  server.on("/api/reset_stats", HTTP_POST, handleApiResetStats);
  server.on("/api/reboot", HTTP_POST, handleApiReboot);
  server.on("/api/factory_reset", HTTP_POST, handleApiFactoryReset);

  // Captive portal probe endpoints
  server.on("/generate_204", HTTP_GET, handleCaptiveOrNotFound);
  server.on("/hotspot-detect.html", HTTP_GET, handleCaptiveOrNotFound);
  server.on("/fwlink", HTTP_GET, handleCaptiveOrNotFound);
  server.on("/ncsi.txt", HTTP_GET, handleCaptiveOrNotFound);
  server.onNotFound(handleCaptiveOrNotFound);

  server.on("/update", HTTP_GET, handleOtaGet);
  server.on("/update", HTTP_POST, handleOtaPostDone, handleOtaUpload);
  server.begin();
}

inline void webStartDns() {
  dnsServer.start(53, "*", WiFi.softAPIP());
}

inline void webStopDns() {
  dnsServer.stop();
}

inline void webLoop() {
  if (apActive) {
    dnsServer.processNextRequest();
  }
  server.handleClient();
  if (scheduledRebootMs > 0 && (int32_t)(millis() - scheduledRebootMs) >= 0) {
    ESP.restart();
  }
}
