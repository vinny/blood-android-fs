# Builds the signed Android demo APK (arm64-v8a) without Gradle.
# Requires: blood, ANDROID_HOME, ANDROID_NDK_HOME, javac, keytool.
$ErrorActionPreference = "Stop"

$Root = (Resolve-Path "$PSScriptRoot\..").Path
$Demo = "$Root\examples\android-permission-demo"
$Out = "$Root\build\apk"
$BloodSo = "$Root\build\demo_blood\libblood_fs_demo.so"

$Sdk = $env:ANDROID_HOME
if (-not $Sdk) { $Sdk = $env:ANDROID_SDK_ROOT }
if (-not $Sdk -or -not (Test-Path $Sdk)) {
    throw "ANDROID_HOME or ANDROID_SDK_ROOT must point to the Android SDK."
}

$Ndk = $env:ANDROID_NDK_HOME
if (-not $Ndk) { $Ndk = $env:ANDROID_NDK_ROOT }
if (-not $Ndk) { $Ndk = $env:NDK_HOME }
if (-not $Ndk -or -not (Test-Path $Ndk)) {
    throw "ANDROID_NDK_HOME must point to the Android NDK."
}

$BuildTools = Get-ChildItem "$Sdk\build-tools" -Directory | Sort-Object Name -Descending | Select-Object -First 1
if (-not $BuildTools) { throw "No build-tools found under $Sdk\build-tools." }
$Bt = $BuildTools.FullName

$Platform = Get-ChildItem "$Sdk\platforms" -Directory -Filter "android-*" | Sort-Object Name -Descending | Select-Object -First 1
if (-not $Platform) { throw "No platform found under $Sdk\platforms." }
$AndroidJar = "$($Platform.FullName)\android.jar"

$Strip = Get-ChildItem "$Ndk\toolchains\llvm\prebuilt" -Recurse -Filter "llvm-strip.exe" | Select-Object -First 1
if (-not $Strip) { throw "llvm-strip.exe not found under $Ndk." }

# Ensure Blood selects the NDK clang for android-arm64 instead of host clang.
$SavedBloodCc = $env:BLOOD_CC
Remove-Item Env:BLOOD_CC -ErrorAction SilentlyContinue

try {
    New-Item -ItemType Directory -Force -Path (Split-Path $BloodSo) | Out-Null
    if (Test-Path $Out) { Remove-Item $Out -Recurse -Force }
    New-Item -ItemType Directory -Force -Path "$Out\classes", "$Out\dex", "$Out\lib\arm64-v8a" | Out-Null

    Push-Location $Root
    try {
        & blood build blood_fs_demo.main --emit cdylib --target android-arm64 -o $BloodSo
        if ($LASTEXITCODE -ne 0) { throw "blood build failed with exit code $LASTEXITCODE" }
    } finally {
        Pop-Location
    }

    $SoPath = "$Out\lib\arm64-v8a\libblood_fs_demo.so"
    Copy-Item $BloodSo $SoPath -Force
    & $Strip.FullName --strip-unneeded $SoPath

    & javac -source 11 -target 11 -cp $AndroidJar -d "$Out\classes" `
        "$Demo\src\main\java\com\vinny\bloodfs\BloodFsActivity.java"
    if ($LASTEXITCODE -ne 0) { throw "javac failed with exit code $LASTEXITCODE" }

    $ClassFiles = Get-ChildItem "$Out\classes\com\vinny\bloodfs" -Filter "*.class" | Select-Object -ExpandProperty FullName
    & "$Bt\d8.bat" --min-api 28 --lib $AndroidJar --output "$Out\dex" @ClassFiles
    if ($LASTEXITCODE -ne 0) { throw "d8 failed with exit code $LASTEXITCODE" }

    & "$Bt\aapt2.exe" link -I $AndroidJar --manifest "$Demo\AndroidManifest.xml" `
        --min-sdk-version 28 --target-sdk-version 35 `
        --version-code 4 --version-name 0.2.3 `
        -o "$Out\unsigned.apk"
    if ($LASTEXITCODE -ne 0) { throw "aapt2 link failed with exit code $LASTEXITCODE" }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $Zip = [System.IO.Compression.ZipFile]::Open("$Out\unsigned.apk", [System.IO.Compression.ZipArchiveMode]::Update)
    try {
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Zip, "$Out\dex\classes.dex", "classes.dex", [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Zip, $SoPath, "lib/arm64-v8a/libblood_fs_demo.so", [System.IO.Compression.CompressionLevel]::NoCompression) | Out-Null
    } finally {
        $Zip.Dispose()
    }

    & "$Bt\zipalign.exe" -f -p 4 "$Out\unsigned.apk" "$Out\aligned.apk"
    if ($LASTEXITCODE -ne 0) { throw "zipalign failed with exit code $LASTEXITCODE" }

    $Ks = "$env:USERPROFILE\.android\debug.keystore"
    if (-not (Test-Path $Ks)) {
        New-Item -ItemType Directory -Force -Path "$env:USERPROFILE\.android" | Out-Null
        & keytool -genkey -v -keystore $Ks -storepass android -alias androiddebugkey -keypass android -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
        if ($LASTEXITCODE -ne 0) { throw "keytool failed with exit code $LASTEXITCODE" }
    }

    $FinalApk = "$Out\blood_fs_demo.apk"
    & "$Bt\apksigner.bat" sign --ks $Ks --ks-pass pass:android --key-pass pass:android --out $FinalApk "$Out\aligned.apk"
    if ($LASTEXITCODE -ne 0) { throw "apksigner failed with exit code $LASTEXITCODE" }

    $Size = (Get-Item $FinalApk).Length
    $SoSize = (Get-Item $SoPath).Length
    Write-Output "Built $FinalApk ($Size bytes, libblood_fs_demo.so stripped: $SoSize bytes)"
} finally {
    if ($SavedBloodCc) {
        $env:BLOOD_CC = $SavedBloodCc
    }
}
