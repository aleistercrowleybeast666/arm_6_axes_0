'use strict';
const {contextBridge, ipcRenderer}=require('electron');
contextBridge.exposeInMainWorld('armDesktop',{
  onDevices: handler=>ipcRenderer.on('arm:devices',(_event,list)=>handler(list)),
  select: id=>ipcRenderer.send('arm:select',id)
});
