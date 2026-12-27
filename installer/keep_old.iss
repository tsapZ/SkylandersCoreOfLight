// The [Code] part that keeps an update from leaving nothing behind (included by CoreOfLight.iss).
// An antivirus program can take the new launcher away right after the setup wrote it (a false alarm, issue #225):
// the old one was replaced by then, so the player had no launcher at all. So the setup keeps the old program aside,
// looks for a few seconds whether the new one is still there, and puts the old one back if it isn't.
// Uses MyAppExeName and the message AntivirusTookIt.

function OldCopy: String;
begin
  Result := ExpandConstant('{app}\{#MyAppExeName}.old');
end;

// The new program is there and can be opened: a file the antivirus has just locked or emptied can't.
function LauncherIsThere: Boolean;
var
  F: TFileStream;
begin
  Result := False;
  if not FileExists(ExpandConstant('{app}\{#MyAppExeName}')) then exit;
  try
    F := TFileStream.Create(ExpandConstant('{app}\{#MyAppExeName}'), fmOpenRead or fmShareDenyNone);
    try
      Result := F.Size > 0;
    finally
      F.Free;
    end;
  except
    Result := False;
  end;
end;

// [Files] BeforeInstall of the program itself.
procedure KeepOldLauncher;
begin
  DeleteFile(OldCopy);
  if FileExists(ExpandConstant('{app}\{#MyAppExeName}')) then
    FileCopy(ExpandConstant('{app}\{#MyAppExeName}'), OldCopy, False);
end;

// Waits that long at most; False as soon as the new program is gone.
function StaysThere(Seconds: Integer): Boolean;
var
  I: Integer;
begin
  Result := LauncherIsThere;
  for I := 1 to Seconds * 4 do begin
    if not Result then exit;
    Sleep(250);
    Result := LauncherIsThere;
  end;
end;

// After everything is installed: looks after the new program, starts it if the launcher asked for the update
// (/RELAUNCH=1: it quit for it, so it comes back), and looks again, as some antivirus programs only step in at the start.
procedure CurStepChanged(CurStep: TSetupStep);
var
  NewExe: String;
  Start, Good: Boolean;
  Code: Integer;
begin
  if CurStep <> ssPostInstall then exit;
  NewExe := ExpandConstant('{app}\{#MyAppExeName}');
  Start := ExpandConstant('{param:RELAUNCH|0}') = '1';
  if not FileExists(OldCopy) then begin
    if Start then Exec(NewExe, '', ExpandConstant('{app}'), SW_SHOWNORMAL, ewNoWait, Code);
    exit;
  end;
  Good := StaysThere(3);
  if Good and Start then
    Good := Exec(NewExe, '', ExpandConstant('{app}'), SW_SHOWNORMAL, ewNoWait, Code) and StaysThere(3);
  if Good then begin
    DeleteFile(OldCopy);
    exit;
  end;
  DeleteFile(NewExe);
  if not FileCopy(OldCopy, NewExe, False) then exit;
  DeleteFile(OldCopy);
  // MsgBox and not SuppressibleMsgBox: the launcher's own update runs with /SUPPRESSMSGBOXES, and this one has to be seen.
  MsgBox(CustomMessage('AntivirusTookIt'), mbInformation, MB_OK);
  if Start then Exec(NewExe, '', ExpandConstant('{app}'), SW_SHOWNORMAL, ewNoWait, Code);
end;
