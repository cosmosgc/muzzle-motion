package com.muzzlemotion.mic;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanResult;
import android.content.Context;
import android.content.pm.PackageManager;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.MediaRecorder;
import android.os.Bundle;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import org.json.JSONArray;
import org.json.JSONObject;
import java.util.UUID;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

public final class MainActivity extends Activity {
    private static final int MIC_PERMISSION = 101, RATE = 16000;
    private static final int BLE_PERMISSION = 102;
    private static final UUID BLE_SERVICE=UUID.fromString("89f1a4b0-32c7-4c1c-9b3e-1d6f70670000");
    private static final UUID BLE_CONTROL=UUID.fromString("89f1a4b0-32c7-4c1c-9b3e-1d6f70670001");
    private static final UUID BLE_STATUS=UUID.fromString("89f1a4b0-32c7-4c1c-9b3e-1d6f70670002");
    private static final UUID BLE_CATALOG=UUID.fromString("89f1a4b0-32c7-4c1c-9b3e-1d6f70670003");
    private static final UUID BLE_USAGE=UUID.fromString("89f1a4b0-32c7-4c1c-9b3e-1d6f70670004");
    private static final UUID CCCD=UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    private volatile boolean running = false;
    private Thread worker;
    private AudioRecord recorder;
    private EditText address;
    private TextView status;
    private Button toggle;
    private Bars bars;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic controlCharacteristic;
    private volatile BluetoothGattCharacteristic usageCharacteristic;
    private BluetoothLeScanner scanner;
    private TextView bleStatus;
    private TextView usageText;
    private Button bleConnect;
    private Button usageRefresh;
    private int usageRequestId=0;
    private boolean usagePending=false, usageBlePending=false;
    private final Runnable usageTimeout=()->{
        if(!usageBlePending)return;
        usageBlePending=false;
        // A timed-out GATT read may complete late. Use Wi-Fi until reconnect
        // rather than confusing that callback with another usage read.
        usageCharacteristic=null;
        refreshUsageWifi();
    };
    private SeekBar brightnessControl;
    private LinearLayout moodsContainer, overlaysContainer, mouthsContainer;
    private volatile boolean catalogLoaded=false;
    private boolean scanning=false;
    private final Handler mainHandler=new Handler(Looper.getMainLooper());
    private final Runnable stopScan=()->finishScan();

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setStatusBarColor(Color.rgb(8, 13, 23));
        getWindow().setNavigationBarColor(Color.rgb(8, 13, 23));
        LinearLayout page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        page.setPadding(28, 32, 28, 24);
        page.setBackgroundColor(Color.rgb(8, 13, 23));
        TextView heading = label("MUZZLE MOTION", 23, 0xFF67E8F9);
        page.addView(heading);
        String appVersion="?";
        try{appVersion=getPackageManager().getPackageInfo(getPackageName(),0).versionName;}
        catch(PackageManager.NameNotFoundException ignored){}
        page.addView(label("Android app v"+appVersion,12,0xFFAABCCA));
        page.addView(label("BLE face controls · Wi-Fi microphone spectrum", 15, Color.WHITE));
        page.addView(label("BLUETOOTH CONTROLS · BLE",16,0xFF67E8F9));
        bleStatus=label("Not connected. Wi-Fi settings are unchanged.",14,0xFFB8F5FC);
        page.addView(bleStatus);
        bleConnect=new Button(this);
        bleConnect.setText("Find Muzzle Motion over BLE");
        bleConnect.setOnClickListener(v->{if(gatt!=null)disconnectBle();else requestBleScan();});
        page.addView(bleConnect);
        page.addView(label("Mood (provided by ESP32)",14,0xFFAABCCA));
        moodsContainer=new LinearLayout(this);moodsContainer.setOrientation(LinearLayout.VERTICAL);
        page.addView(moodsContainer);
        page.addView(label("Overlay (provided by ESP32)",14,0xFFAABCCA));
        overlaysContainer=new LinearLayout(this);overlaysContainer.setOrientation(LinearLayout.VERTICAL);
        page.addView(overlaysContainer);
        page.addView(label("Mouth style (provided by ESP32)",14,0xFFAABCCA));
        mouthsContainer=new LinearLayout(this);mouthsContainer.setOrientation(LinearLayout.VERTICAL);
        page.addView(mouthsContainer);
        page.addView(label("Brightness",14,0xFFAABCCA));
        brightnessControl=new SeekBar(this);
        brightnessControl.setMax(100);brightnessControl.setProgress(20);
        brightnessControl.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
            @Override public void onProgressChanged(SeekBar bar,int value,boolean user){}
            @Override public void onStartTrackingTouch(SeekBar bar){}
            @Override public void onStopTrackingTouch(SeekBar bar){
                sendBle("{\"brightness\":"+bar.getProgress()+"}");
            }
        });
        page.addView(brightnessControl);
        page.addView(actionButton("Enable boop reactions",()->sendBle("{\"reactions\":true}")));
        page.addView(actionButton("Boop ♥",()->sendBle("{\"boopNow\":true}")));
        page.addView(label("ESP32 USAGE · BLE / WI-FI",16,0xFF67E8F9));
        usageText=label("Tap Refresh to read usage over BLE or Wi-Fi.",14,0xFFB8F5FC);
        usageText.setTextIsSelectable(true);
        page.addView(usageText);
        TextView addressLabel=label("ESP32 IP · Wi-Fi diagnostics and microphone",14,0xFFAABCCA);
        page.addView(addressLabel);
        address = new EditText(this);
        address.setId(View.generateViewId());
        addressLabel.setLabelFor(address.getId());
        address.setText(getPreferences(0).getString("ip", "192.168.4.1"));
        address.setSingleLine(true);
        address.setTextColor(Color.WHITE);
        address.setHintTextColor(0xFF9AB2C5);
        address.setHint("192.168.4.1");
        page.addView(address);
        usageRefresh=actionButton("Refresh ESP32 usage",this::refreshUsage);
        page.addView(usageRefresh);
        page.addView(label("Main-loop active time is an estimate, not total CPU utilization. " +
            "It includes time when Wi-Fi/BLE tasks interrupt the loop.",13,0xFFAABCCA));
        page.addView(label("Only BLE control is used; the ESP32 does not receive phone media audio. " +
            "Wi-Fi stays available for the dashboard and phone-mic feature.",13,0xFFAABCCA));
        page.addView(label("PHONE MICROPHONE · OVER WI-FI",16,0xFF67E8F9));
        page.addView(label("Frequency bars from your phone microphone", 15, Color.WHITE));
        toggle = new Button(this);
        toggle.setText("Start microphone spectrum");
        toggle.setOnClickListener(v -> { if (running) stop(); else requestStart(); });
        page.addView(toggle);
        bars = new Bars(this);
        page.addView(bars, new LinearLayout.LayoutParams(-1, 180));
        status = label("Mic off. Set Audio spectrum to Phone mic in the ESP32 dashboard.", 15, 0xFFB8F5FC);
        page.addView(status);
        page.addView(label(
            "This app sends only 16 volume bands, never recordings. Music can keep playing " +
            "through your phone speaker, though Android may change routing or suppress " +
            "speaker sound in the mic on some devices. Keep this app visible while active. " +
            "For online music, connect both phone and ESP32 to your home Wi-Fi.", 14, 0xFFAABCCA));
        ScrollView scroll=new ScrollView(this);
        scroll.addView(page);
        setContentView(scroll);
    }

    private Button actionButton(String text,Runnable action) {
        Button button=new Button(this);button.setText(text);
        button.setOnClickListener(v->action.run());return button;
    }
    private void addOptions(LinearLayout container,JSONArray items,int perRow,String setting)
        throws org.json.JSONException {
        container.removeAllViews();
        LinearLayout row=null;
        for(int i=0;i<items.length();i++){
            if(i%perRow==0){
                row=new LinearLayout(this);
                container.addView(row);
            }
            final String value=items.getString(i);
            final int index=i;
            String label=value.substring(0,1).toUpperCase()+value.substring(1);
            row.addView(actionButton(label,()->sendBle("{\""+setting+"\":"+
                ("mouthStyle".equals(setting)?Integer.toString(index):JSONObject.quote(value))+"}")),
                new LinearLayout.LayoutParams(0,-2,1));
        }
    }
    private void showBleCatalog(String payload){
        try{
            JSONObject data=new JSONObject(payload);
            if(data.getInt("version")!=1)throw new org.json.JSONException("Unsupported BLE catalog version");
            JSONArray moods=data.getJSONArray("moods"),overlays=data.getJSONArray("overlays");
            JSONArray mouths=data.getJSONArray("mouthStyles");
            if(moods.length()==0||overlays.length()==0||mouths.length()==0)
                throw new org.json.JSONException("Empty BLE catalog");
            addOptions(moodsContainer,moods,4,"face");
            addOptions(overlaysContainer,overlays,3,"overlay");
            addOptions(mouthsContainer,mouths,3,"mouthStyle");
            catalogLoaded=true;
        }catch(Exception error){
            bleStatus.setText("Cannot load BLE options: "+error.getMessage());
        }
    }
    private void refreshUsage(){
        if(usagePending)return;
        BluetoothGatt connection=gatt;
        BluetoothGattCharacteristic usage=usageCharacteristic;
        if(connection==null||usage==null){refreshUsageWifi();return;}
        usagePending=true;usageBlePending=true;++usageRequestId;
        usageRefresh.setEnabled(false);
        usageText.setText("Reading ESP32 usage over BLE…");
        try{
            if(!connection.readCharacteristic(usage)){
                finishUsageRequest();
                usageText.setText("BLE is busy. Tap Refresh again.");
            }else mainHandler.postDelayed(usageTimeout,8000);
        }catch(SecurityException error){
            finishUsageRequest();
            usageText.setText("Bluetooth permission denied.");
        }
    }
    private void finishUsageRequest(){
        mainHandler.removeCallbacks(usageTimeout);
        usagePending=false;usageBlePending=false;
        usageRefresh.setEnabled(true);
    }
    private void refreshUsageWifi(){
        mainHandler.removeCallbacks(usageTimeout);
        usageBlePending=false;
        final int request=++usageRequestId;
        String ip=privateIp(address.getText().toString());
        if(ip==null){
            finishUsageRequest();
            usageText.setText("Enter the ESP32 private IP address above, then retry.");return;
        }
        getPreferences(0).edit().putString("ip",ip).apply();
        usagePending=true;
        usageRefresh.setEnabled(false);
        usageText.setText("Reading ESP32 usage over Wi-Fi at "+ip+"…");
        new Thread(()->{
            HttpURLConnection connection=null;
            try{
                connection=(HttpURLConnection)new URL("http://"+ip+"/api/status").openConnection();
                connection.setConnectTimeout(3000);
                connection.setReadTimeout(3000);
                connection.setInstanceFollowRedirects(false);
                connection.setRequestMethod("GET");
                int code=connection.getResponseCode();
                if(code!=200)throw new IOException("HTTP "+code);
                ByteArrayOutputStream bytes=new ByteArrayOutputStream();
                try(InputStream input=connection.getInputStream()){
                    byte[] chunk=new byte[1024];
                    int count;
                    while((count=input.read(chunk))!=-1){
                        if(bytes.size()+count>4096)throw new IOException("Response too large");
                        bytes.write(chunk,0,count);
                    }
                }
                String payload=new String(bytes.toByteArray(),StandardCharsets.UTF_8);
                runOnUiThread(()->{
                    if(request!=usageRequestId)return;
                    finishUsageRequest();
                    showUsage(payload,"Wi-Fi · "+ip);
                });
            }catch(Exception error){
                String message=error.getMessage();
                runOnUiThread(()->{
                    if(request!=usageRequestId)return;
                    finishUsageRequest();
                    usageText.setText("Wi-Fi usage unavailable at "+ip+
                        " (connect to the ESP32 hotspot/LAN): "+message);
                });
            }finally{
                if(connection!=null)connection.disconnect();
            }
        },"muzzle-usage").start();
    }
    private void showUsage(String payload,String source){
        try{
            JSONObject data=new JSONObject(payload);
            long uptime=data.getLong("uptimeMs")/1000;
            int free=data.getInt("freeHeap"), total=data.getInt("heapSize");
            int minimum=data.getInt("minFreeHeap"), largest=data.getInt("largestAlloc");
            if(total<=0||free<0||free>total||minimum<0||largest<0)
                throw new org.json.JSONException("Invalid heap values");
            usageText.setText(String.format(java.util.Locale.US,
                "%s · updated %s\nUptime: %dh %dm %ds\n"+
                "Last reset: %s\n"+
                "Heap: %,d / %,d bytes free (%.1f%% used)\n"+
                "Largest allocation: %,d bytes · lowest free: %,d bytes\n"+
                "Firmware: %,d bytes · flash chip: %,d bytes\n"+
                "FPS: %.1f · render: %.1f ms\n"+
                "Main-loop active: %.1f%% (not total CPU)",
                source,java.text.DateFormat.getTimeInstance().format(new java.util.Date()),
                uptime/3600,(uptime/60)%60,uptime%60,data.getString("resetReason"),
                free,total,(total-free)*100.0/total,largest,minimum,
                data.getLong("firmwareBytes"),data.getLong("flashBytes"),
                data.getDouble("fps"),data.getDouble("renderMs"),
                data.getDouble("loopActivePct")));
        }catch(Exception error){
            usageText.setText("Invalid ESP32 usage data: "+error.getMessage());
        }
    }

    private String[] blePermissions(){
        if(Build.VERSION.SDK_INT>=31)return new String[]{
            Manifest.permission.BLUETOOTH_SCAN,Manifest.permission.BLUETOOTH_CONNECT};
        return new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
    }

    private boolean hasBlePermissions(){
        for(String permission:blePermissions())
            if(checkSelfPermission(permission)!=PackageManager.PERMISSION_GRANTED)return false;
        return true;
    }

    private void requestBleScan(){
        if(!hasBlePermissions()){
            requestPermissions(blePermissions(),BLE_PERMISSION);return;
        }
        BluetoothManager manager=(BluetoothManager)getSystemService(BLUETOOTH_SERVICE);
        BluetoothAdapter adapter=manager==null?null:manager.getAdapter();
        if(adapter==null||!adapter.isEnabled()){
            bleStatus.setText("Turn on Bluetooth, then tap Find again.");return;
        }
        scanner=adapter.getBluetoothLeScanner();
        if(scanner==null){bleStatus.setText("BLE scanning is unavailable on this phone.");return;}
        scanning=true;bleConnect.setEnabled(false);bleStatus.setText("Searching for MuzzleMotion…");
        try{
            scanner.startScan(scanCallback);
            mainHandler.postDelayed(stopScan,12000);
        }catch(SecurityException error){
            scanning=false;bleConnect.setEnabled(true);bleStatus.setText("Bluetooth permission denied.");
        }
    }

    private final ScanCallback scanCallback=new ScanCallback(){
        @Override public void onScanResult(int callbackType,ScanResult result){
            BluetoothDevice device=result.getDevice();
            String name=null;
            if(result.getScanRecord()!=null)name=result.getScanRecord().getDeviceName();
            if(name==null)try{name=device.getName();}catch(SecurityException ignored){}
            if("MuzzleMotion".equals(name))connectBle(device);
        }
        @Override public void onScanFailed(int errorCode){
            runOnUiThread(()->{finishScan();bleStatus.setText("BLE scan failed ("+errorCode+").");});
        }
    };

    private void finishScan(){
        if(!scanning)return;
        scanning=false;mainHandler.removeCallbacks(stopScan);
        try{if(scanner!=null)scanner.stopScan(scanCallback);}catch(SecurityException ignored){}
        runOnUiThread(()->{
            bleConnect.setEnabled(true);
            if(gatt==null)bleStatus.setText("Device not found. Keep the ESP32 powered and try again.");
        });
    }

    private void connectBle(BluetoothDevice device){
        if(!scanning)return;
        finishScan();
        catalogLoaded=false;
        runOnUiThread(()->bleStatus.setText("Connecting to MuzzleMotion…"));
        try{gatt=device.connectGatt(this,false,gattCallback,BluetoothDevice.TRANSPORT_LE);}
        catch(SecurityException error){runOnUiThread(()->bleStatus.setText("Bluetooth permission denied."));}
    }

    private final BluetoothGattCallback gattCallback=new BluetoothGattCallback(){
        @Override public void onConnectionStateChange(BluetoothGatt connection,int status,int newState){
            if(newState==BluetoothProfile.STATE_CONNECTED){
                try{
                    if(!connection.requestMtu(256))connection.discoverServices();
                }catch(SecurityException ignored){connection.discoverServices();}
            }else if(newState==BluetoothProfile.STATE_DISCONNECTED){
                usageCharacteristic=null;
                runOnUiThread(()->{
                    catalogLoaded=false;
                    moodsContainer.removeAllViews();overlaysContainer.removeAllViews();
                    mouthsContainer.removeAllViews();
                    bleStatus.setText("BLE disconnected.");
                    bleConnect.setText("Find Muzzle Motion over BLE");
                    if(usageBlePending) {
                        ++usageRequestId;finishUsageRequest();
                        usageText.setText("BLE disconnected. Tap Refresh to use Wi-Fi.");
                    }
                });
                connection.close();if(gatt==connection)gatt=null;controlCharacteristic=null;
            }
        }
        @Override public void onMtuChanged(BluetoothGatt connection,int mtu,int status){
            connection.discoverServices();
        }
        @Override public void onServicesDiscovered(BluetoothGatt connection,int status){
            gatt=connection;
            BluetoothGattService service=connection.getService(BLE_SERVICE);
            BluetoothGattCharacteristic control=service==null?null:service.getCharacteristic(BLE_CONTROL);
            BluetoothGattCharacteristic state=service==null?null:service.getCharacteristic(BLE_STATUS);
            BluetoothGattCharacteristic catalog=service==null?null:service.getCharacteristic(BLE_CATALOG);
            BluetoothGattCharacteristic usage=service==null?null:service.getCharacteristic(BLE_USAGE);
            if(status!=BluetoothGatt.GATT_SUCCESS||control==null||state==null||catalog==null){
                runOnUiThread(()->bleStatus.setText("Device service mismatch; update the ESP32 firmware."));
                try{connection.disconnect();}catch(SecurityException ignored){}
                connection.close();gatt=null;return;
            }
            gatt=connection;controlCharacteristic=control;usageCharacteristic=usage;
            try{
                connection.setCharacteristicNotification(state,true);
                BluetoothGattDescriptor descriptor=state.getDescriptor(CCCD);
                if(descriptor!=null){
                    descriptor.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                    if(!connection.writeDescriptor(descriptor))connection.readCharacteristic(catalog);
                }else connection.readCharacteristic(catalog);
            }catch(SecurityException ignored){}
            runOnUiThread(()->{bleConnect.setText("Disconnect BLE");
                bleStatus.setText("Connected over BLE. Wi-Fi remains available.");
                usageRefresh.setEnabled(!usagePending);
                if(!usagePending)usageText.setText(usage==null?
                    "BLE usage not in Android's service list. Refresh will use Wi-Fi.":
                    "Tap Refresh to read ESP32 usage over BLE.");});
        }
        @Override public void onCharacteristicChanged(BluetoothGatt connection,
                                                        BluetoothGattCharacteristic characteristic){
            if(BLE_STATUS.equals(characteristic.getUuid())){
                String payload=new String(characteristic.getValue(),StandardCharsets.UTF_8);
                runOnUiThread(()->showBleStatus(payload));
            }
        }
        @Override public void onCharacteristicRead(BluetoothGatt connection,
                                                    BluetoothGattCharacteristic characteristic,int status){
            if(BLE_CATALOG.equals(characteristic.getUuid())){
                if(status==BluetoothGatt.GATT_SUCCESS){
                    String payload=new String(characteristic.getValue(),StandardCharsets.UTF_8);
                    runOnUiThread(()->showBleCatalog(payload));
                }else runOnUiThread(()->bleStatus.setText("Could not read BLE option list."));
                BluetoothGattService service=connection.getService(BLE_SERVICE);
                BluetoothGattCharacteristic state=service==null?null:service.getCharacteristic(BLE_STATUS);
                if(state!=null)connection.readCharacteristic(state);
            }else if(status==BluetoothGatt.GATT_SUCCESS&&BLE_STATUS.equals(characteristic.getUuid())){
                String payload=new String(characteristic.getValue(),StandardCharsets.UTF_8);
                runOnUiThread(()->showBleStatus(payload));
            }else if(BLE_USAGE.equals(characteristic.getUuid())){
                String payload=status==BluetoothGatt.GATT_SUCCESS?
                    new String(characteristic.getValue(),StandardCharsets.UTF_8):null;
                runOnUiThread(()->{
                    if(gatt!=connection||!usageBlePending)return;
                    if(payload==null)refreshUsageWifi();
                    else {
                        finishUsageRequest();
                        showUsage(payload,"BLE");
                    }
                });
            }
        }
        @Override public void onCharacteristicWrite(BluetoothGatt connection,
                                                     BluetoothGattCharacteristic characteristic,int status){
            if(status!=BluetoothGatt.GATT_SUCCESS)
                runOnUiThread(()->bleStatus.setText("BLE command failed ("+status+")."));
        }
        @Override public void onDescriptorWrite(BluetoothGatt connection,
                                                 BluetoothGattDescriptor descriptor,int status){
            if(CCCD.equals(descriptor.getUuid())){
                BluetoothGattService service=connection.getService(BLE_SERVICE);
                BluetoothGattCharacteristic catalog=service==null?null:service.getCharacteristic(BLE_CATALOG);
                if(catalog!=null)connection.readCharacteristic(catalog);
            }
        }
    };

    private void showBleStatus(String payload){
        if(!catalogLoaded)return; // Do not hide a catalog read/parse error.
        try{
            org.json.JSONObject state=new org.json.JSONObject(payload);
            if(state.has("brightness"))brightnessControl.setProgress(state.getInt("brightness"));
            bleStatus.setText((state.optBoolean("ok",true)?"Connected":"Rejected")+
                " · "+state.optString("activeFace",state.optString("face","face"))+
                " · brightness "+state.optInt("brightness",brightnessControl.getProgress())+"%"+
                (state.has("message")?" · "+state.optString("message"):""));
        }catch(Exception ignored){bleStatus.setText(payload);}
    }

    private void sendBle(String json){
        BluetoothGatt connection=gatt;
        BluetoothGattCharacteristic characteristic=controlCharacteristic;
        if(connection==null||characteristic==null){bleStatus.setText("Connect to the ESP32 over BLE first.");return;}
        try{
            characteristic.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
            characteristic.setValue(json.getBytes(StandardCharsets.UTF_8));
            if(!connection.writeCharacteristic(characteristic))bleStatus.setText("BLE command queue is busy.");
        }catch(SecurityException error){bleStatus.setText("Bluetooth permission denied.");}
    }

    private void disconnectBle(){
        if(gatt!=null){
            try{gatt.disconnect();}catch(SecurityException ignored){}
        }
        controlCharacteristic=null;
        if(gatt==null)runOnUiThread(()->bleConnect.setText("Find Muzzle Motion over BLE"));
    }

    private TextView label(String text, int size, int color) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(color);
        view.setPadding(0, 10, 0, 10);
        return view;
    }

    // Restrict cleartext HTTP to private IPv4 addresses chosen by the user.
    private static String privateIp(String input) {
        String[] parts = input.trim().split("\\.", -1);
        if (parts.length != 4) return null;
        int[] p = new int[4];
        for (int i = 0; i < 4; i++) {
            if (!parts[i].matches("[0-9]{1,3}")) return null;
            p[i] = Integer.parseInt(parts[i]);
            if (p[i] > 255) return null;
        }
        if (!(p[0] == 10 || p[0] == 172 && p[1] >= 16 && p[1] <= 31 ||
              p[0] == 192 && p[1] == 168)) return null;
        return p[0] + "." + p[1] + "." + p[2] + "." + p[3];
    }

    private void requestStart() {
        if (privateIp(address.getText().toString()) == null) {
            status.setText("Enter a private IPv4 address, such as 192.168.4.1.");
            return;
        }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, MIC_PERMISSION);
            return;
        }
        start();
    }

    @Override public void onRequestPermissionsResult(int request, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(request, permissions, results);
        if(request==BLE_PERMISSION){
            if(hasBlePermissions())requestBleScan();
            else bleStatus.setText("Bluetooth permission is needed to find the ESP32.");
            return;
        }
        if (request == MIC_PERMISSION && results.length > 0 &&
            results[0] == PackageManager.PERMISSION_GRANTED) start();
        else status.setText("Microphone permission is needed for phone-mic bars.");
    }

    private void start() {
        if (running) return;
        final String ip = privateIp(address.getText().toString());
        if (ip == null) { status.setText("Invalid private IP address."); return; }
        getPreferences(0).edit().putString("ip", ip).apply();
        running = true;
        toggle.setText("Stop microphone");
        status.setText("Connecting to ESP32…");
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        worker = new Thread(() -> capture("http://" + ip + "/api/"), "muzzle-mic");
        worker.start();
    }

    private void capture(String base) {
        try {
            post(base + "state", "{\"audioMode\":4}");
            AudioManager manager = (AudioManager) getSystemService(AUDIO_SERVICE);
            boolean raw = "true".equals(manager.getProperty(
                AudioManager.PROPERTY_SUPPORT_AUDIO_SOURCE_UNPROCESSED));
            int source = raw ? MediaRecorder.AudioSource.UNPROCESSED : MediaRecorder.AudioSource.MIC;
            int minimum = AudioRecord.getMinBufferSize(RATE, AudioFormat.CHANNEL_IN_MONO,
                AudioFormat.ENCODING_PCM_16BIT);
            recorder = new AudioRecord(source, RATE, AudioFormat.CHANNEL_IN_MONO,
                AudioFormat.ENCODING_PCM_16BIT, Math.max(minimum * 2, 4096));
            if (recorder.getState() != AudioRecord.STATE_INITIALIZED)
                throw new IOException("Microphone could not initialize");
            recorder.startRecording();
            short[] pcm = new short[Spectrum.SAMPLES];
            int offset = 0, frame = 0;
            while (running) {
                int read = recorder.read(pcm, offset, pcm.length - offset, AudioRecord.READ_BLOCKING);
                if (read < 0) throw new IOException("Microphone read failed: " + read);
                offset += read;
                if (offset < pcm.length) continue;
                offset = 0;
                if (++frame % 3 != 0) continue; // ~10 updates per second
                int[] levels = Spectrum.analyze(pcm, RATE);
                StringBuilder json = new StringBuilder("[");
                for (int i = 0; i < levels.length; i++) {
                    if (i != 0) json.append(',');
                    json.append(levels[i]);
                }
                json.append(']');
                post(base + "audio", json.toString());
                runOnUiThread(() -> {
                    bars.setLevels(levels);
                    status.setText("Streaming 16 frequency bands to " + base.substring(7, base.length() - 5));
                });
            }
        } catch (Exception error) {
            if (running) runOnUiThread(() -> status.setText("Stopped: " + error.getMessage()));
        } finally {
            if (recorder != null) {
                try { recorder.stop(); } catch (IllegalStateException ignored) {}
                recorder.release();
                recorder = null;
            }
            running = false;
            runOnUiThread(() -> {
                toggle.setText("Start microphone spectrum");
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            });
        }
    }

    private static void post(String address, String json) throws IOException {
        HttpURLConnection conn = (HttpURLConnection) new URL(address).openConnection();
        try {
            conn.setConnectTimeout(1500);
            conn.setReadTimeout(1500);
            conn.setInstanceFollowRedirects(false);
            conn.setRequestMethod("POST");
            conn.setRequestProperty("Content-Type", "application/json");
            conn.setDoOutput(true);
            byte[] payload = json.getBytes(StandardCharsets.UTF_8);
            conn.setFixedLengthStreamingMode(payload.length);
            try (OutputStream out = conn.getOutputStream()) { out.write(payload); }
            int code = conn.getResponseCode();
            if (code != 200) throw new IOException("ESP32 returned HTTP " + code);
        } finally { conn.disconnect(); }
    }

    private void stop() {
        running = false;
        if (recorder != null) {
            try { recorder.stop(); } catch (IllegalStateException ignored) {}
        }
        status.setText("Mic off. No audio data is being sent.");
        bars.setLevels(new int[Spectrum.BANDS]);
    }

    @Override protected void onStop() {
        stop(); // no background recording or foreground-service permission
        ++usageRequestId;
        if(usagePending)usageText.setText("Usage read cancelled. Tap Refresh to retry.");
        finishUsageRequest();
        if(scanning)finishScan();
        disconnectBle();
        super.onStop();
    }

    private static final class Bars extends View {
        private final Paint paint = new Paint();
        private int[] levels = new int[Spectrum.BANDS];
        Bars(Context context) { super(context); }
        void setLevels(int[] next) { levels = next.clone(); invalidate(); }
        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            canvas.drawColor(Color.rgb(12, 22, 35));
            float width = getWidth() / (float) Spectrum.BANDS;
            for (int i = 0; i < levels.length; i++) {
                paint.setColor(i < 8 ? 0xFF22D3EE : 0xFFF472B6);
                float height = getHeight() * levels[i] / 100f;
                canvas.drawRect(i * width + 2, getHeight() - height,
                    (i + 1) * width - 2, getHeight(), paint);
            }
        }
    }
}
