; Inno Setup 6 script: Windows installer for the Particle Delay VST3.
;
; Installs   build\ParticleDelay_artefacts\Release\VST3\Particle Delay.vst3
; into       {commoncf64}\VST3\Particle Delay.vst3   (C:\Program Files\Common Files\VST3)
;
; Build the plugin first, then compile this script (paths are relative to this file):
;   cmake -B build -DPARTICLEDELAY_COPY_AFTER_BUILD=OFF
;   cmake --build build --config Release
;   iscc scripts\package_win.iss
;
; Overrides (ISCC /D switches):
;   /DAppVersion=1.2.3          version shown in the installer and file name
;   /DBuildDir=C:\path\to\build  CMake build directory
; The installer is written to dist\ParticleDelay-<version>-Windows.exe.

#ifndef AppVersion
  ; Keep in step with project(... VERSION) in CMakeLists.txt.
  #define AppVersion "0.1.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build"
#endif

#define AppName      "Particle Delay"
#define AppPublisher "Chieng"
#define Vst3Bundle   BuildDir + "\ParticleDelay_artefacts\Release\VST3\Particle Delay.vst3"

; -----------------------------------------------------------------------------
; Code signing (Azure Trusted Signing) — disabled until a signing account exists.
;
; 1. Sign the plugin binary itself BEFORE running ISCC, so hosts and SmartScreen
;    see a signed DLL:
;      signtool sign /v /fd SHA256 /tr http://timestamp.acs.microsoft.com /td SHA256 ^
;        /dlib "%LOCALAPPDATA%\Microsoft\MicrosoftTrustedSigningClientTools\Azure.CodeSigning.Dlib.dll" ^
;        /dmdf "C:\path\to\metadata.json" ^
;        "build\ParticleDelay_artefacts\Release\VST3\Particle Delay.vst3\Contents\x86_64-win\Particle Delay.vst3"
;    metadata.json: { "Endpoint": "https://<region>.codesigning.azure.net",
;                     "CodeSigningAccountName": "<account>",
;                     "CertificateProfileName": "<profile>" }
;
; 2. Let ISCC sign the installer and uninstaller: uncomment the two lines in
;    [Setup] below and define the "azuresign" tool on the command line:
;      iscc "/Sazuresign=signtool sign /v /fd SHA256 /tr http://timestamp.acs.microsoft.com /td SHA256 /dlib ""<dlib path>"" /dmdf ""<metadata.json>"" $f" scripts\package_win.iss
; -----------------------------------------------------------------------------

[Setup]
; AppId identifies this product to Windows for upgrades and uninstall. Never change it.
AppId={{88323855-EBB0-4B7E-9065-2B96A7A1E6C8}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
VersionInfoVersion={#AppVersion}
; {app} only holds the uninstaller; the plugin goes to the shared VST3 folder.
DefaultDirName={commonpf64}\{#AppPublisher}\{#AppName}
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
UninstallDisplayName={#AppName}
OutputDir=..\dist
OutputBaseFilename=ParticleDelay-{#AppVersion}-Windows
;SignTool=azuresign
;SignedUninstaller=yes

[Files]
Source: "{#Vst3Bundle}\*"; DestDir: "{commoncf64}\VST3\{#AppName}.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
