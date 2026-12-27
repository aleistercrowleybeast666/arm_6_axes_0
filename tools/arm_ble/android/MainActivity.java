package cn.linqiao.armble;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.pm.PackageManager;
import android.graphics.Insets;
import android.os.*;
import android.util.Base64;
import android.view.WindowInsets;
import android.webkit.*;
import android.widget.ArrayAdapter;
import org.json.JSONObject;

import java.io.IOException;
import java.util.ArrayList;
import java.util.UUID;

@SuppressWarnings("deprecation")
public final class MainActivity extends Activity {
    private static final String ORIGIN = "https://appassets.androidplatform.net/";
    private static final int PERMISSIONS = 41;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ArrayList<BluetoothDevice> found = new ArrayList<>();
    private WebView page;
    private BluetoothLeScanner scanner;
    private ScanCallback scan;
    private AlertDialog chooser;
    private BluetoothGatt gatt;
    private int pendingId, pendingOp;
    private boolean stopped;

    private static UUID uuid(int n) {
        return UUID.fromString("0000a600-6c71-4172-6d36-72396600000" + n);
    }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        page = new WebView(this);
        setContentView(page);
        if (Build.VERSION.SDK_INT >= 35) {
            page.setOnApplyWindowInsetsListener((v, window) -> {
                Insets insets = window.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                v.setPadding(insets.left, insets.top, insets.right, insets.bottom);
                return window;
            });
        }
        WebSettings settings = page.getSettings();
        settings.setAllowFileAccess(false);
        settings.setAllowContentAccess(false);
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true); // Local chain library on the fixed asset origin.
        settings.setCacheMode(WebSettings.LOAD_NO_CACHE);
        settings.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
        page.setWebViewClient(new WebViewClient() {
            @Override public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest req) {
                return true;
            }
            @Override public WebResourceResponse shouldInterceptRequest(WebView view, WebResourceRequest req) {
                String url = req.getUrl().toString();
                if (url.startsWith(ORIGIN)) {
                    String name = url.substring(ORIGIN.length());
                    if (name.matches("[a-z]+\\.(html|css|js)")) {
                        String mime = name.endsWith(".html") ? "text/html" :
                                      name.endsWith(".js") ? "application/javascript" : "text/css";
                        try {
                            return new WebResourceResponse(mime, "UTF-8", getAssets().open("web/" + name));
                        } catch (IOException ignored) { }
                    }
                }
                return new WebResourceResponse("text/plain", "UTF-8", null);
            }
        });
        page.addJavascriptInterface(new Bridge(), "AndroidBle");
        page.loadUrl(ORIGIN + "index.html");
    }

    public final class Bridge {
        @JavascriptInterface public void request(int id, int operation, String value) {
            ui.post(() -> handle(id, operation, value));
        }
    }

    private void handle(int id, int operation, String value) {
        if (operation == 0) { closeLink(); return; }
        if (page == null || stopped || id <= 0 || pendingId != 0) return;
        pendingId = id;
        pendingOp = operation;
        try {
            if (operation == 1) {
                String[] required = Build.VERSION.SDK_INT >= 31
                    ? new String[]{Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT}
                    : new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
                for (String permission : required) {
                    if (checkSelfPermission(permission) != PackageManager.PERMISSION_GRANTED) {
                        requestPermissions(required, PERMISSIONS);
                        return;
                    }
                }
                startScan();
                return;
            }
            if (gatt == null || (operation != 2 && operation != 4 && operation != 5 && operation != 6))
                throw new IllegalStateException();
            BluetoothGattService service = gatt.getService(uuid(1));
            BluetoothGattCharacteristic chr = service == null ? null : service.getCharacteristic(uuid(operation));
            if (chr == null) { finishReply("未找到配套蓝牙服务，请检查无线固件", null); return; }
            boolean submitted;
            if (operation == 5) {
                byte[] bytes = Base64.decode(value, Base64.NO_WRAP);
                if (bytes.length != 20) throw new IllegalArgumentException();
                int type = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT;
                if (Build.VERSION.SDK_INT >= 33) {
                    submitted = gatt.writeCharacteristic(chr, bytes, type) == BluetoothStatusCodes.SUCCESS;
                } else {
                    chr.setWriteType(type);
                    submitted = chr.setValue(bytes) && gatt.writeCharacteristic(chr);
                }
            } else {
                submitted = gatt.readCharacteristic(chr);
            }
            if (!submitted) finishReply("蓝牙请求未受理", null);
        } catch (RuntimeException error) { finishReply("检查蓝牙开关、权限和连接", null); }
    }

    @Override public void onRequestPermissionsResult(int code, String[] names, int[] grants) {
        super.onRequestPermissionsResult(code, names, grants);
        if (code != PERMISSIONS || pendingOp != 1 || stopped) return;
        for (int grant : grants) {
            if (grant != PackageManager.PERMISSION_GRANTED) {
                finishReply("请允许附近设备或蓝牙扫描所需的位置权限", null);
                return;
            }
        }
        if (grants.length == 0) { finishReply("已取消权限申请", null); return; }
        try { startScan(); }
        catch (RuntimeException error) { finishReply("无法启动蓝牙扫描", null); }
    }

    private void startScan() {
        BluetoothManager manager = getSystemService(BluetoothManager.class);
        BluetoothAdapter adapter = manager == null ? null : manager.getAdapter();
        if (adapter == null || !adapter.isEnabled()) { finishReply("请先开启系统蓝牙", null); return; }
        scanner = adapter.getBluetoothLeScanner();
        if (scanner == null) { finishReply("无法使用蓝牙扫描", null); return; }
        found.clear();
        ArrayAdapter<String> names = new ArrayAdapter<>(this, android.R.layout.simple_list_item_1);
        chooser = new AlertDialog.Builder(this).setTitle("正在查找 LQ- 设备…")
            .setAdapter(names, (dialog, which) -> {
                if (pendingOp != 1 || which >= found.size()) return;
                stopScan();
                try {
                    gatt = found.get(which).connectGatt(this, false, callbacks, BluetoothDevice.TRANSPORT_LE);
                    if (gatt == null) finishReply("无法发起连接", null);
                } catch (RuntimeException error) { finishReply("无法连接设备", null); }
            })
            .setNegativeButton("取消", (dialog, which) -> cancelScan())
            .setOnCancelListener(dialog -> cancelScan()).show();
        scan = new ScanCallback() {
            @Override public void onScanResult(int type, ScanResult result) {
                if (scan != this || result.getScanRecord() == null) return;
                String name = result.getScanRecord().getDeviceName();
                if (name == null || !name.startsWith("LQ-") || found.contains(result.getDevice())) return;
                found.add(result.getDevice());
                names.add(name + "    " + result.getRssi() + " dBm");
                chooser.setTitle("选择机械臂");
            }
            @Override public void onScanFailed(int code) {
                if (scan == this) { stopScan(); finishReply("扫描失败，请稍后重试 (" + code + ")", null); }
            }
        };
        ScanCallback current = scan;
        scanner.startScan(null, new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), scan);
        ui.postDelayed(() -> {
            if (scan == current) {
                stopScan();
                finishReply("扫描已结束，请确认蓝牙、定位服务以及设备未被占用", null);
            }
        }, 20000);
    }

    private void cancelScan() { stopScan(); finishReply("已取消扫描", null); }
    private void stopScan() {
        ScanCallback old = scan;
        scan = null;
        if (scanner != null && old != null) {
            try { scanner.stopScan(old); } catch (RuntimeException ignored) { }
        }
        if (chooser != null) { chooser.dismiss(); chooser = null; }
    }

    private final BluetoothGattCallback callbacks = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt link, int status, int state) {
            ui.post(() -> {
                if (link != gatt) return;
                if (status != BluetoothGatt.GATT_SUCCESS || state == BluetoothProfile.STATE_DISCONNECTED) {
                    lostLink();
                } else if (state == BluetoothProfile.STATE_CONNECTED) {
                    try { if (!link.discoverServices()) lostLink(); }
                    catch (RuntimeException error) { lostLink(); }
                }
            });
        }
        @Override public void onServicesDiscovered(BluetoothGatt link, int status) {
            ui.post(() -> {
                if (link != gatt || pendingOp != 1) return;
                boolean ok = status == BluetoothGatt.GATT_SUCCESS && link.getService(uuid(1)) != null;
                finishReply(ok ? "" : "设备没有麟巧蓝牙服务", null);
            });
        }
        @Override public void onCharacteristicRead(BluetoothGatt link, BluetoothGattCharacteristic chr,
                                                   byte[] bytes, int status) {
            completeGatt(link, chr, bytes, status);
        }
        @Override public void onCharacteristicRead(BluetoothGatt link, BluetoothGattCharacteristic chr, int status) {
            if (Build.VERSION.SDK_INT < 33) completeGatt(link, chr, chr.getValue(), status);
        }
        @Override public void onCharacteristicWrite(BluetoothGatt link, BluetoothGattCharacteristic chr, int status) {
            completeGatt(link, chr, null, status);
        }
    };

    private void completeGatt(BluetoothGatt link, BluetoothGattCharacteristic chr, byte[] bytes, int status) {
        ui.post(() -> {
            if (link != gatt || pendingOp < 2 || !chr.getUuid().equals(uuid(pendingOp))) return;
            finishReply(status == BluetoothGatt.GATT_SUCCESS ? "" : "蓝牙请求失败 (" + status + ")", bytes);
        });
    }

    private void finishReply(String error, byte[] bytes) {
        int id = pendingId;
        pendingId = pendingOp = 0;
        if (id == 0 || page == null) return;
        String value = bytes == null ? "" : Base64.encodeToString(bytes, Base64.NO_WRAP);
        page.evaluateJavascript("window.armReply(" + id + "," + JSONObject.quote(error) + ",'" + value + "')", null);
    }

    private void closeLink() {
        pendingId = pendingOp = 0;
        stopScan();
        BluetoothGatt link = gatt;
        gatt = null;
        if (link != null) {
            try { link.disconnect(); } catch (RuntimeException ignored) { }
            try { link.close(); } catch (RuntimeException ignored) { }
        }
    }

    private void lostLink() {
        closeLink();
        if (page != null) page.evaluateJavascript("window.armDisconnected?.()", null);
    }

    @Override protected void onStart() { super.onStart(); stopped = false; }
    @Override protected void onStop() {
        stopped = true;
        if (gatt != null || pendingId != 0) lostLink();
        super.onStop();
    }
    @Override protected void onDestroy() {
        closeLink();
        page.removeJavascriptInterface("AndroidBle");
        page.destroy();
        page = null;
        super.onDestroy();
    }
}
