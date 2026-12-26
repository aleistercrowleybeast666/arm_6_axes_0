'use strict';
const ArmTransport = (() => {
  const uuid = ArmProtocol.uuid;

  function desktop(disconnected) {
    let device, handles, closed = false;
    return {
      async connect() {
        if (!navigator.bluetooth) throw Error('当前环境不支持蓝牙，请使用 Windows 或 Android 安装包');
        device = await navigator.bluetooth.requestDevice({
          filters: [{ namePrefix: 'LQ-' }], optionalServices: [uuid(1)]
        });
        if (closed) throw Error('已取消连接');
        device.addEventListener('gattserverdisconnected', () => { if (!closed) disconnected(); });
        const server = await device.gatt.connect();
        if (closed) { server.disconnect(); throw Error('已取消连接'); }
        const service = await server.getPrimaryService(uuid(1));
        const list = await service.getCharacteristics();
        handles = new Map(list.map(chr => [chr.uuid, chr]));
        if (!handles.has(uuid(2))) throw Error('未找到麟巧设备信息');
      },
      async read(n) {
        const value = await handles.get(uuid(n)).readValue();
        return new Uint8Array(value.buffer, value.byteOffset, value.byteLength).slice();
      },
      write(bytes) { return handles.get(uuid(5)).writeValueWithResponse(bytes); },
      close() {
        closed = true;
        if (device?.gatt.connected) device.gatt.disconnect();
        window.armDesktop?.select('');
      }
    };
  }

  // The Android bridge accepts only connect, close and the four known characteristics.
  let counter = 0, pending, lost;
  window.armReply = (id, error, base64) => {
    if (id !== pending?.id) return;
    const {resolve, reject} = pending;
    pending = null;
    if (error) reject(Error(error));
    else resolve(Uint8Array.from(atob(base64), ch => ch.charCodeAt(0)));
  };
  window.armDisconnected = () => lost?.();
  function native(disconnected) {
    lost = disconnected;
    const call = (operation, bytes) => new Promise((resolve,reject) => {
      if (pending) return reject(Error('蓝牙正忙'));
      const id = ++counter;
      pending = {id, resolve, reject};
      AndroidBle.request(id, operation, bytes ? btoa(String.fromCharCode(...bytes)) : '');
    });
    return {
      connect: () => call(1), read: n => call(n), write: bytes => call(5, bytes),
      close() {
        lost = null;
        pending?.reject(Error('已断开'));
        pending = null;
        AndroidBle.request(0, 0, '');
      }
    };
  }
  return {create: disconnected => window.AndroidBle ? native(disconnected) : desktop(disconnected)};
})();
