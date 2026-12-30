; SPDX-License-Identifier: AGPL-3.0-only
#include BuildRoot + "\Version.iss"

[Setup]
AppId=Wiseman.SuzEQ.VST3.x64
AppName=SuzEQ
AppVersion={#SuzEQVersion}
AppVerName=SuzEQ {#SuzEQVersion}
AppPublisher=Wiseman
VersionInfoCompany=Wiseman
VersionInfoVersion={#FileVersion}
VersionInfoProductVersion={#SuzEQVersion}
VersionInfoDescription=SuzEQ VST® 3 Setup
AppCopyright={#SetupCopyright}
DefaultDirName={autopf}\Wiseman\SuzEQ
UsePreviousAppDir=no
UsePreviousTasks=no
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
DisableReadyPage=no
DisableFinishedPage=no
PrivilegesRequired=admin
SetupArchitecture=x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=no
RestartApplications=no
AllowCancelDuringInstall=no
SetupMutex=Global\Wiseman.SuzEQ.Install.x64
UninstallDisplayName=SuzEQ {#SuzEQVersion} (VST3)
WizardStyle=classic dynamic
UsePreviousLanguage=no
WizardSmallImageFile={#BuildRoot}\SuzEQ.png
InfoBeforeFile={#BuildRoot}\Notices.txt
Compression=lzma2
SolidCompression=yes
OutputDir={#BuildRoot}\Downloads
OutputBaseFilename=Install SuzEQ

[Messages]
WelcomeLabel1=Welcome to the SuzEQ {#SuzEQVersion} Setup Wizard
WelcomeLabel2=This will install the SuzEQ VST® 3 equalizer for all users.%n%nClose your audio host before continuing. Check your custom scan folders for other copies of SuzEQ.%n%nSave important projects and presets separately. Older projects may sound different.
WizardInfoBefore=Requirements, privacy and licence
InfoBeforeLabel=Requires an AVX2 processor, a Windows x64 VST3 host and the Visual C++ x64 runtime.
ConfirmUninstall=Remove SuzEQ {#SuzEQVersion} from this computer for all users?%n%nPresets, projects and saved backups will stay in place.

[Files]
Source: "{#BuildRoot}\SuzEQFiles.exe"; Flags: dontcopy
Source: "{#BuildRoot}\SuzEQGuard.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildRoot}\Notices.txt"; DestDir: "{app}"; Flags: ignoreversion

[Code]
var
  Choice: TInputOptionWizardPage;
  Worker, Identity, Operation, Previous, Saved, Answer: String;
  Applied, CleanupError: Boolean;
  Lines: TArrayOfString;

function InitializeSetup: Boolean;
begin
  Result := not WizardSilent;
end;

procedure InitializeWizard;
begin
  ExtractTemporaryFile('SuzEQFiles.exe');
  Worker := ExpandConstant('{tmp}\SuzEQFiles.exe');
  Choice := CreateInputOptionPage(wpInfoBefore, 'Automatic backup',
    'Keep a copy of the previous version of SuzEQ?',
    'This applies to the plug-in only. Your presets and projects stay in place.' + #13#10#13#10 +
    'Backup location if you choose Yes:' + #13#10 + ExpandConstant('{commoncf64}\SuzEQ Backups'),
    True, False);
  Choice.Add('Yes, save a verified backup before replacing SuzEQ.');
  Choice.Add('No, replace SuzEQ without keeping a backup.');
  Choice.SelectedValueIndex := -1;
end;

function RunWorker(Args: String): String;
var
  Code: Integer;
begin
  Result := '';
  SetArrayLength(Lines, 0);
  DeleteFile(Worker + '.txt');
  if not Exec(Worker, Args, '', SW_HIDE, ewWaitUntilTerminated, Code) then begin
    Result := SysErrorMessage(Code);
    Exit;
  end;
  LoadStringsFromFile(Worker + '.txt', Lines);
  if Code <> 0 then begin
    Result := 'Setup could not verify the SuzEQ installation.';
    if GetArrayLength(Lines) > 0 then Result := Lines[0];
  end;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Error: String;
begin
  Result := True;
  if CurPageID = wpWelcome then begin
    repeat
      Error := RunWorker('scan');
      if (Error = '') and (GetArrayLength(Lines) <> 3) then Error := 'Incomplete installation check.';
      if Error = '' then Break;
      if MsgBox(Error, mbError, MB_RETRYCANCEL) <> IDRETRY then begin
        Result := False;
        Exit;
      end;
    until False;
    Identity := Lines[0];
    Operation := Lines[1];
    Previous := Lines[2];
    Choice.SelectedValueIndex := -1;
    Answer := '';
    if Identity = 'fresh' then Answer := 'fresh';
  end;
  if (CurPageID = wpInfoBefore) and (Identity <> 'fresh') then begin
    Answer := '';
    Choice.SelectedValueIndex := -1;
  end;
  if CurPageID = Choice.ID then begin
    case Choice.SelectedValueIndex of
      0: Answer := 'yes';
      1: Answer := 'no';
    else
      MsgBox('Select Yes or No to continue.', mbInformation, MB_OK);
      Result := False;
    end;
  end;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = Choice.ID) and (Identity = 'fresh');
end;

function UpdateReadyMemo(Space, NewLine, UserInfo, Dir, SetupType, Components, Group, Tasks: String): String;
begin
  Result := Operation + ' SuzEQ {#SuzEQVersion} for all users' + NewLine +
    ExpandConstant('{commoncf64}\VST3\SuzEQ.vst3') + NewLine + NewLine;
  if Identity <> 'fresh' then begin
    Result := Result + 'Existing version: ' + Previous + NewLine;
    if Answer = 'yes' then
      Result := Result + 'Automatic backup: Yes' + NewLine + ExpandConstant('{commoncf64}\SuzEQ Backups')
    else
      Result := Result + 'Automatic backup: No. The current plug-in will be overwritten.';
  end;
end;

function Attributes(Path: String): Cardinal;
  external 'GetFileAttributesW@kernel32.dll stdcall';

function DirectPath(Path: String): Boolean;
var
  Bits: Cardinal;
begin
  Result := True;
  while Length(Path) > 3 do begin
    Bits := Attributes(Path);
    if (Bits <> $FFFFFFFF) and ((Bits and $400) <> 0) then begin
      Result := False;
      Exit;
    end;
    Path := ExtractFileDir(Path);
  end;
end;

// Previous guards are data only. Only the guard from this build may run.
function SafeApp(Installing: Boolean): Boolean;
var
  Tool, Notice, ToolHash, NoticeHash: String;
begin
  Result := False;
  Tool := ExpandConstant('{app}\SuzEQGuard.exe');
  Notice := ExpandConstant('{app}\Notices.txt');
  if not (DirectPath(Tool) and DirectPath(Notice)) then Exit;
  if DirExists(Tool) or DirExists(Notice) then Exit;
  if Installing and not FileExists(Tool) and not FileExists(Notice) then begin
    Result := True;
    Exit;
  end;
  if not (FileExists(Tool) and FileExists(Notice)) then Exit;
  try
    ToolHash := GetSHA256OfFile(Tool);
    NoticeHash := GetSHA256OfFile(Notice);
    Result := (CompareText(ToolHash, '{#GuardHash}') = 0) and
              (CompareText(NoticeHash, '{#NoticesHash}') = 0);
    if Installing and not Result then begin
      // Match all four hashes to one approved release, never separate lists.
      #include BuildRoot + "\Previous.iss"
    end;
  except
    Result := False;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := 'Review the installation and choose Yes or No before replacing SuzEQ.';
  if Applied or (Identity = '') or (Answer = '') then Exit;
  if not SafeApp(True) then begin
    Result := 'Setup could not verify the previous SuzEQ setup files. Check the installed version, SuzEQGuard.exe and Notices.txt.';
    Exit;
  end;
  if CompareText(WizardDirValue, ExpandConstant('{autopf}\Wiseman\SuzEQ')) <> 0 then begin
    Result := 'Please use the default setup location.';
    Exit;
  end;
  Result := RunWorker(Answer + ' ' + Identity);
  if Result <> '' then Exit;
  Saved := '';
  if GetArrayLength(Lines) > 0 then Saved := Lines[0];
  Applied := True;
end;

procedure EndTransaction(Mode: String);
var
  Error: String;
begin
  Applied := False;
  if (Mode = 'finish') and (Answer = 'fresh') then Exit;
  Error := RunWorker(Mode + ' ' + Identity + ' "' + Saved + '"');
  if Error <> '' then begin
    CleanupError := True;
    SuppressibleMsgBox(Error + #13#10 + 'Check the recovery location: ' + Saved, mbError, MB_OK, IDOK);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and Applied then EndTransaction('finish');
end;

procedure DeinitializeSetup;
begin
  if Applied then EndTransaction('undo');
end;

procedure CurPageChanged(CurPageID: Integer);
var
  Info: String;
begin
  if CurPageID = wpFinished then begin
    Info := 'SuzEQ {#SuzEQVersion} has been installed. Restart your audio host and rescan VST3 effects.';
    if Answer = 'yes' then Info := Info + #13#10#13#10 + 'Previous version saved to:' + #13#10 + Saved;
    if Answer = 'no' then begin
      if CleanupError then Info := Info + #13#10#13#10 + 'Check temporary files at ' + Saved
      else Info := Info + #13#10#13#10 + 'No backup was saved.';
    end;
    WizardForm.FinishedLabel.Caption := Info;
    WizardForm.FinishedLabel.AdjustHeight;
  end;
end;

function Guard(Mode: String): Boolean;
var
  App, Tool: String;
  Code: Integer;
begin
  Result := False;
  App := ExpandConstant('{app}');
  if CompareText(App, ExpandConstant('{autopf}\Wiseman\SuzEQ')) <> 0 then Exit;
  if not SafeApp(False) then Exit;
  Tool := App + '\SuzEQGuard.exe';
  try
    if not FileExists(Tool) then Exit;
    Result := Exec(Tool, Mode, App, SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0);
  except
    Result := False;
  end;
end;

function InitializeUninstall: Boolean;
begin
  Result := (not UninstallSilent) and Guard('check');
  if not Result then
    SuppressibleMsgBox('Use Installed apps and confirm removal. Close your host and check for changed, linked or duplicate SuzEQ files. Setup will leave them in place.', mbError, MB_OK, IDOK);
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usUninstall then
    if not Guard('remove') then
    RaiseException('Removal stopped. Please check the SuzEQ files and close your host.');
end;
