'use strict';
// Centidegrees on the wire, degrees in the UI, millimetres in the kinematic model.
const ArmProtocol = (() => {
  const model = 0x4425ba64;
  const prone = [0, 100.5, 12, 0, -22.5, 0];
  const ready = [0, 35, 75, 0, -20, 0];
  const limits = [[-167,167],[-92,105],[-147,157],[-172,172],[-122,122],[-177,177]];
  const uuid = n => '0000a600-6c71-4172-6d36-72396600000' + n;
  const op = { claim: 1, step: 2, prone: 3, stop: 4, point: 5 };
  const errors = ['', '密码或会话校验失败', '请在连接后短按 SW2', '控制器未授权运动', '已有任务或正在升级',
    '主控通信未确认', '目标或路径超出限制', '指令格式错误', '指令序号已用', '主控拒绝了操作',
    '停止未确认，请检查实体急停与机械支撑', '控制已过期，请核对实物状态', '实际起点偏差超过 1°，未执行本段'];
  const states = ['空闲', '接收动作', '轨迹就绪', '运动中', '示教中', '录制完成', '运动完成', '故障'];
  const motionErrors = ['', '占用中', '文件格式', '校验失败', '模型不符', '轨迹限制', '驱动未就绪',
    '容量已满', '总线故障', '响应超时', '首姿不符', '跟随偏差'];

  function view(bytes) {
    if (!(bytes instanceof Uint8Array) || bytes.length !== 20) throw Error('蓝牙数据长度错误');
    return new DataView(bytes.buffer, bytes.byteOffset, bytes.length);
  }

  function session(bytes) {
    const data = view(bytes);
    if (!data.getUint32(12, true)) throw Error('主控离线');
    if (data.getUint32(16, true) !== model) throw Error('机械模型不匹配');
    return bytes;
  }

  function decode(bytes) {
    const data = view(bytes), flags = bytes[1];
    if (bytes[0] !== 1 || bytes[2] > 7) throw Error('蓝牙协议版本或状态未知');
    const online = !!(flags & 1), match = online && !!(flags & 64);
    return {
      online, match, execute: match && !!(flags & 2), window: !!(flags & 8),
      unlocked: !!(flags & 16), owned: !!(flags & 32), state: bytes[2], result: bytes[3],
      ack: data.getUint16(4, true), error: bytes[6], seconds: bytes[7],
      joints: match && (flags & 4) ? limits.map((_, i) => data.getInt16(8 + i * 2, true) / 100) : null
    };
  }

  async function key(password) {
    const raw = new TextEncoder().encode(password);
    if (raw.length < 6 || raw.length > 63) throw Error('请输入 6 至 63 字节的设备密码');
    if (!globalThis.crypto?.subtle) throw Error('本地认证不可用，请使用安装包');
    return crypto.subtle.importKey('raw', raw, {name:'HMAC', hash:'SHA-256'}, false, ['sign']);
  }

  async function encode(auth, challenge, seq, action, axis = 0, step = 0) {
    if (!Number.isInteger(seq) || seq < 1 || seq > 65535) throw Error('请重新连接设备');
    if (![op.claim,op.step,op.prone,op.stop].includes(action) || !Number.isInteger(axis) || axis < 0 || axis >= 6 ||
        (action === op.step ? ![0.5,1,2].includes(Math.abs(step)) : (axis || step)))
      throw Error('无效的操作');
    const bytes = new Uint8Array(20), data = view(bytes);
    bytes[0] = 1;
    bytes[1] = action;
    data.setUint16(2, seq, true);
    bytes[4] = axis;
    data.setInt16(6, step * 100, true);
    const message = new Uint8Array(28);
    message.set(session(challenge));
    message.set(bytes.subarray(0, 8), 20);
    const tag = new Uint8Array(await crypto.subtle.sign('HMAC', auth, message));
    bytes.set(tag.subarray(0, 12), 8);
    return bytes;
  }

  // ATT writes are limited to 20 bytes. Only the signed commit starts a move.
  async function encodePoint(auth, challenge, seq, from, to) {
    if (!Number.isInteger(seq) || seq < 1 || seq > 65535) throw Error('请重新连接设备');
    if (!pathAllowed(from,to)) throw Error('路径受限');
    const frame = (type,q) => {
      const bytes = new Uint8Array(20), data = view(bytes);
      bytes.set([1,type]);
      data.setUint16(2,seq,true);
      q?.forEach((angle,i)=>{
        if (Math.abs(Math.round(angle*100)-angle*100)>1e-7) throw Error('角度最多两位小数');
        data.setInt16(4+i*2,Math.round(angle*100),true);
      });
      return bytes;
    };
    const a=frame(0x81,from), b=frame(0x82,to), commit=frame(op.point);
    const message=new Uint8Array(68);
    message.set(session(challenge));
    message.set(commit.subarray(0,8),20);
    message.set(a,28);
    message.set(b,48);
    const tag=new Uint8Array(await crypto.subtle.sign('HMAC',auth,message));
    commit.set(tag.subarray(0,12),8);
    return [a,b,commit];
  }

  function allowed(q) {
    if (!Array.isArray(q) || q.length !== 6 || !limits.every(([lo,hi],i) =>
        Number.isFinite(q[i]) && q[i] >= lo && q[i] <= hi)) return false;
    return !(q[1] > 70 && q[1]+q[2] > 115 || q[1] < -55 && q[1]+q[2] < -115);
  }

  // Same straight joint-space segment and coupled guards as Program_CrossesTableGuard.
  // This only checks the model's angular constraints. It cannot see the table or tools.
  function pathAllowed(start,end) {
    if (!allowed(start) || !allowed(end)) return false;
    const [a,b]=start[1]<=end[1]?[start,end]:[end,start];
    const lo=Math.round(a[1]*100), hi=Math.round(b[1]*100);
    const sumLo=lo+Math.round(a[2]*100), sumHi=hi+Math.round(b[2]*100);
    const sumAt=q2=>sumLo*(hi-q2)+sumHi*(q2-lo);
    const bound=11500*(hi-lo);
    return !(lo<=7000 && hi>7000 && sumAt(7000)>bound ||
             lo< -5500 && hi>= -5500 && sumAt(-5500)< -bound);
  }

  function geometry(q) {
    const translations = [[0,0,0],[0,0,236.907],[0,-35,330],[0,0,0],[0,0,251],[0,-131,0]];
    let basis = [[1,0,0],[0,1,0],[0,0,1]], origin = [0,0,0];
    const frames = [{basis,origin}];
    const transform = v => basis.map((row,i) => row.reduce((sum,w,j) => sum + w*v[j], origin[i]));
    const joints = translations.map((offset,i) => {
      origin = transform(offset);
      const rad = q[i] * Math.PI / 180, c = Math.cos(rad), s = Math.sin(rad);
      basis = basis.map(([x,y,z]) => [0,3,5].includes(i)
        ? [x*c+y*s, y*c-x*s, z] : [x*c-z*s, y, x*s+z*c]);
      frames.push({basis,origin});
      return origin;
    });
    return { frames, joints, corner:transform([0,0,176]), tip:transform([-160.644,-81.204,116]),
      tcp:transform([-80.322,-40.602,146]) };
  }
  return {model, prone, ready, limits, uuid, op, errors, states, motionErrors, decode, session,
    key, encode, encodePoint, allowed, pathAllowed, geometry};
})();
if (typeof module !== 'undefined') module.exports = ArmProtocol;
