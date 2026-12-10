@echo off
setlocal EnableExtensions
pushd "%~dp0" || goto :failure
if not defined ANDROID_HOME set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not defined JAVA_HOME (
  if exist "C:\Program Files\Java\jdk-24\bin\javac.exe" set "JAVA_HOME=C:\Program Files\Java\jdk-24"
)
set "TOOLS=%ANDROID_HOME%\build-tools\35.0.0"
set "ANDROID_JAR=%ANDROID_HOME%\platforms\android-35\android.jar"
if not exist "%TOOLS%\aapt.exe" goto :missing
if not exist "%ANDROID_JAR%" goto :missing
if not exist "%JAVA_HOME%\bin\javac.exe" goto :missing

rem Keep APK classes separate from host-only Spectrum tests in build\classes.
rem Remove only generated compiler/D8 outputs, never the signing keystore.
if exist build\apk-classes rmdir /s /q build\apk-classes
if exist build\dex rmdir /s /q build\dex
if exist build\apk-classes goto :failure
if exist build\dex goto :failure
mkdir build\apk-classes
if errorlevel 1 goto :failure
mkdir build\dex
if errorlevel 1 goto :failure
"%TOOLS%\aapt.exe" package -f -M AndroidManifest.xml -S res -I "%ANDROID_JAR%" -F build\unsigned.apk
if errorlevel 1 goto :failure
"%JAVA_HOME%\bin\javac.exe" -source 8 -target 8 -cp "%ANDROID_JAR%" -d build\apk-classes src\com\muzzlemotion\mic\MainActivity.java src\com\muzzlemotion\mic\Spectrum.java
if errorlevel 1 goto :failure
rem Include all compiler-generated inner/anonymous classes. The BLE callbacks are
rem MainActivity$1/$2/$3; omitting them crashes the Activity during startup.
"%JAVA_HOME%\bin\jar.exe" cf build\app.jar -C build\apk-classes com\muzzlemotion\mic
if errorlevel 1 goto :failure
call "%TOOLS%\d8.bat" --min-api 26 --lib "%ANDROID_JAR%" --output build\dex build\app.jar
if errorlevel 1 goto :failure
pushd build\dex
"%TOOLS%\aapt.exe" add ..\unsigned.apk classes.dex
if errorlevel 1 (
  popd
  goto :failure
)
popd
"%TOOLS%\zipalign.exe" -f 4 build\unsigned.apk build\aligned.apk
if errorlevel 1 goto :failure
if not exist build\debug.keystore (
  "%JAVA_HOME%\bin\keytool.exe" -genkeypair -keystore build\debug.keystore -storepass android -keypass android -alias androiddebugkey -dname "CN=Android Debug,O=Android,C=US" -keyalg RSA -keysize 2048 -validity 10000
  if errorlevel 1 goto :failure
)
call "%TOOLS%\apksigner.bat" sign --ks build\debug.keystore --ks-key-alias androiddebugkey --ks-pass pass:android --key-pass pass:android --out build\MuzzleMotionMic.apk build\aligned.apk
if errorlevel 1 goto :failure
call "%TOOLS%\apksigner.bat" verify build\MuzzleMotionMic.apk
if errorlevel 1 goto :failure
rem Use the manifest version in the download filename to avoid stale phone/browser copies.
for /f "delims=" %%V in ('powershell -NoProfile -Command "[xml]$m=Get-Content -Raw AndroidManifest.xml; $m.DocumentElement.GetAttribute('versionName','http://schemas.android.com/apk/res/android')"') do set "APK_VERSION=%%V"
if not defined APK_VERSION goto :failure
copy /y build\MuzzleMotionMic.apk "build\MuzzleMotionMic-v%APK_VERSION%.apk" >nul
if errorlevel 1 goto :failure
powershell -NoProfile -Command "$ErrorActionPreference='Stop'; $p=Join-Path (Get-Location) 'build\MuzzleMotionMic-v%APK_VERSION%.apk'; $sha=[Security.Cryptography.SHA256]::Create(); $stream=[IO.File]::OpenRead($p); try { $hash=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','').ToLower(); [IO.File]::WriteAllText($p+'.sha256',$hash+'  '+[IO.Path]::GetFileName($p)+[Environment]::NewLine,[Text.Encoding]::ASCII); Write-Output ('SHA256: '+$hash) } finally { $stream.Dispose(); $sha.Dispose() }"
if errorlevel 1 goto :failure
echo.
echo APK ready: %CD%\build\MuzzleMotionMic-v%APK_VERSION%.apk
echo Copy it to your Android phone or install with: adb install -r build\MuzzleMotionMic-v%APK_VERSION%.apk
popd
if /i not "%~1"=="--no-pause" pause
exit /b 0

:missing
echo Install Android SDK Platform 35, Build Tools 35.0.0 and a JDK.
:failure
echo Android APK build failed.
popd
if /i not "%~1"=="--no-pause" pause
exit /b 1
