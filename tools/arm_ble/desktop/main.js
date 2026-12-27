'use strict';
const {app, BrowserWindow, ipcMain} = require('electron');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const page = path.join(__dirname, 'web', 'index.html');
const url = pathToFileURL(page).href;

app.whenReady().then(async () => {
  const smoke = process.argv.includes('--offline-smoke');
  const win = new BrowserWindow({
    width: 1210, height: 890, minWidth: 370, minHeight: 640, show: false,
    autoHideMenuBar: true, backgroundColor: '#f4f7f6',
    webPreferences: {preload: path.join(__dirname, 'preload.js'), sandbox: true,
      contextIsolation: true, nodeIntegration: false}
  });
  win.removeMenu();
  const wc = win.webContents;
  wc.setWindowOpenHandler(() => ({action:'deny'}));
  wc.on('will-navigate', e=>e.preventDefault());
  wc.on('will-attach-webview', e=>e.preventDefault());
  let choose, allowed;
  wc.on('select-bluetooth-device',(event, devices, callback)=>{
    event.preventDefault();
    if(wc.getURL()!==url || smoke) return callback('');
    const list=devices.filter(item=>item.deviceName.startsWith('LQ-'));
    allowed=new Set(list.map(item=>item.deviceId));
    choose=callback;
    wc.send('arm:devices',list);
  });
  ipcMain.on('arm:select',(e,id)=>{
    if(!choose || e.senderFrame!==wc.mainFrame || e.senderFrame.url!==url)return;
    const callback=choose;
    choose=null;
    callback(allowed.has(id)?id:'');
  });
  win.on('close',()=>{if(choose)choose('');});
  await win.loadFile(page);
  if (smoke) {
    const ok=await wc.executeJavaScript(`(() => {
      document.getElementById('demo').click();
      return document.body.dataset.mode==='demo' && !!navigator.bluetooth && !!crypto.subtle &&
        !!window.armDesktop && document.getElementById('x').textContent==='571.1' &&
        document.querySelectorAll('.joint button:enabled').length===12 &&
        window.ArmMesh?.length===7 && document.querySelectorAll('.waypoint').length===6 &&
        !!document.getElementById('arm').dataset.renderer;
    })()`);
    app.exit(ok?0:2);
  } else win.show();
}).catch(error=>{ console.error(error); app.exit(1); });
app.on('window-all-closed',()=>app.quit());
