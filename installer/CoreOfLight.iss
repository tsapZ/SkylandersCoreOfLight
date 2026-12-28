; The installer of the launcher itself (#17): coreoflight.exe with its runtime DLLs into
; %LOCALAPPDATA%\Programs\Core of Light, a Start menu entry, uninstall through Windows. The games'
; setups come from their GitHub Releases (the launcher downloads them, updates.h); a bundle for a
; PC without internet takes them along into {app}\games (package_installer.ps1 -Games), where the
; launcher looks first.
;
; Uninstalling asks what goes along: the games (and their discs), the saves, the figures, the
; launcher's pictures, HD textures, backups and settings. Nothing of that by default.
;
; Built by tools/package_installer.ps1, which stages the files and passes the version from
; CMakeLists.txt (/DMyAppVersion=...).

#ifndef MyAppVersion
  #define MyAppVersion "0.0.0-dev"
#endif
#ifndef MyAppVersionNumbers
  #define MyAppVersionNumbers "0.0.0.0"
#endif
#define MyAppName "Core of Light"
#define MyAppExeName "coreoflight.exe"

[Setup]
; Its own AppId, unlike any game's: Windows keeps one uninstall entry per AppId.
AppId={{1FA9E74A-00AA-4AFF-9258-23027F2EB131}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
; The setup's own file properties; the four numbers come from package_installer.ps1.
VersionInfoVersion={#MyAppVersionNumbers}
VersionInfoProductName={#MyAppName}
VersionInfoProductTextVersion={#MyAppVersion}
VersionInfoDescription={#MyAppName} Setup
DefaultDirName={localappdata}\Programs\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=Output
OutputBaseFilename=CoreOfLightSetup-{#MyAppVersion}
SetupIconFile=..\src\coreoflight.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; The launcher may be running when an update comes: Inno asks to close it.
CloseApplications=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"; InfoBeforeFile: "disclaimer.txt"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"; InfoBeforeFile: "disclaimer_de.txt"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"; InfoBeforeFile: "disclaimer_fr.txt"
Name: "italian"; MessagesFile: "compiler:Languages\Italian.isl"; InfoBeforeFile: "disclaimer_it.txt"
Name: "dutch"; MessagesFile: "compiler:Languages\Dutch.isl"; InfoBeforeFile: "disclaimer_nl.txt"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"; InfoBeforeFile: "disclaimer_es.txt"
Name: "portuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"; InfoBeforeFile: "disclaimer_pt.txt"
Name: "polish"; MessagesFile: "compiler:Languages\Polish.isl"; InfoBeforeFile: "disclaimer_pl.txt"
Name: "swedish"; MessagesFile: "compiler:Languages\Swedish.isl"; InfoBeforeFile: "disclaimer_sv.txt"
Name: "danish"; MessagesFile: "compiler:Languages\Danish.isl"; InfoBeforeFile: "disclaimer_da.txt"
Name: "norwegian"; MessagesFile: "compiler:Languages\Norwegian.isl"; InfoBeforeFile: "disclaimer_no.txt"
Name: "finnish"; MessagesFile: "compiler:Languages\Finnish.isl"; InfoBeforeFile: "disclaimer_fi.txt"

[CustomMessages]
english.UninstallTitle=Uninstall Core of Light
english.UninstallIntro=Core of Light itself is removed. What should go along with it?
english.UninstallGames=The games too (all six Recompiled games and the discs set up for them)
english.UninstallSaves=Saves, achievements and profiles
english.UninstallFigures=The figures (Skylanders\Figures: levels, gold, hats)
english.UninstallData=Pictures, HD textures, save backups and the launcher's settings
english.UninstallKeep=Whatever isn't ticked stays.
english.AntivirusTookIt=Your antivirus program took the new version of Core of Light away, most likely a false alarm. The version you had before is back, and your saves and figures were not touched.%n%nTo get the new one: in Windows Security open Virus & threat protection > Protection history, choose the entry and then Actions > Restore, and update again.
german.UninstallTitle=Core of Light deinstallieren
german.UninstallIntro=Core of Light selbst wird entfernt. Was soll mit weg?
german.UninstallGames=Auch die Spiele (alle sechs Recompiled-Spiele und ihre eingelesenen Discs)
german.UninstallSaves=Spielstände, Erfolge und Profile
german.UninstallFigures=Die Figuren (Skylanders\Figures: Level, Gold, Hüte)
german.UninstallData=Bilder, HD-Texturen, Sicherungen der Spielstände und die Einstellungen von Core of Light
german.UninstallKeep=Was nicht angehakt ist, bleibt.
german.AntivirusTookIt=Dein Virenschutz hat die neue Version von Core of Light entfernt, sehr wahrscheinlich ein Fehlalarm. Deine vorherige Version ist wieder da, Spielstände und Figuren wurden nicht angefasst.%n%nSo bekommst du die neue: Öffne in der Windows-Sicherheit Viren- & Bedrohungsschutz > Schutzverlauf, wähle den Eintrag und dann Aktionen > Wiederherstellen, und starte das Update noch einmal.
french.UninstallTitle=Désinstaller Core of Light
french.UninstallIntro=Core of Light lui-même est supprimé. Que faut-il supprimer avec lui ?
french.UninstallGames=Les jeux aussi (les six jeux Recompiled et leurs disques installés)
french.UninstallSaves=Sauvegardes, succès et profils
french.UninstallFigures=Les figurines (Skylanders\Figures : niveaux, or, chapeaux)
french.UninstallData=Images, textures HD, copies de secours et paramètres du lanceur
french.UninstallKeep=Ce qui n'est pas coché reste.
french.AntivirusTookIt=Ton antivirus a retiré la nouvelle version de Core of Light, sans doute une fausse alerte. La version que tu avais est de retour, et tes sauvegardes et figurines n'ont pas été touchées.%n%nPour avoir la nouvelle : ouvre dans Sécurité Windows Protection contre les virus et menaces > Historique de protection, choisis l'entrée puis Actions > Restaurer, et refais la mise à jour.
italian.UninstallTitle=Disinstalla Core of Light
italian.UninstallIntro=Core of Light viene rimosso. Cosa va eliminato insieme?
italian.UninstallGames=Anche i giochi (i sei giochi Recompiled e i loro dischi configurati)
italian.UninstallSaves=Salvataggi, obiettivi e profili
italian.UninstallFigures=Le statuine (Skylanders\Figures: livelli, oro, cappelli)
italian.UninstallData=Immagini, texture HD, backup dei salvataggi e impostazioni del launcher
italian.UninstallKeep=Quello che non è selezionato resta.
italian.AntivirusTookIt=Il tuo antivirus ha tolto la nuova versione di Core of Light, molto probabilmente per un falso allarme. È tornata la versione che avevi, e i tuoi salvataggi e le tue statuine non sono stati toccati.%n%nPer avere quella nuova: in Sicurezza di Windows apri Protezione da virus e minacce > Cronologia protezione, scegli la voce e poi Azioni > Ripristina, e ripeti l'aggiornamento.
dutch.UninstallTitle=Core of Light verwijderen
dutch.UninstallIntro=Core of Light zelf wordt verwijderd. Wat moet er nog meer weg?
dutch.UninstallGames=Ook de spellen (alle zes de Recompiled-spellen en de discs die ervoor zijn klaargezet)
dutch.UninstallSaves=Opslagbestanden, prestaties en profielen
dutch.UninstallFigures=De figuren (Skylanders\Figures: levels, goud, hoofddeksels)
dutch.UninstallData=Afbeeldingen, HD-textures, back-ups van opslagbestanden en de launcherinstellingen
dutch.UninstallKeep=Wat niet is aangevinkt, blijft.
dutch.AntivirusTookIt=Je virusscanner heeft de nieuwe versie van Core of Light weggehaald, waarschijnlijk een vals alarm. De versie die je had is terug, en je opslagbestanden en figuren zijn niet aangeraakt.%n%nZo krijg je de nieuwe: open in Windows-beveiliging Virus- en bedreigingsbeveiliging > Beveiligingsgeschiedenis, kies de vermelding en daarna Acties > Herstellen, en werk opnieuw bij.
spanish.UninstallTitle=Desinstalar Core of Light
spanish.UninstallIntro=Core of Light se desinstala. ¿Qué más quieres borrar?
spanish.UninstallGames=También los juegos (los seis juegos Recompiled y sus discos configurados)
spanish.UninstallSaves=Guardados, logros y perfiles
spanish.UninstallFigures=Las figuras (Skylanders\Figures: niveles, oro, sombreros)
spanish.UninstallData=Imágenes, texturas HD, copias de seguridad de los guardados y ajustes del launcher
spanish.UninstallKeep=Lo que no esté marcado se queda.
spanish.AntivirusTookIt=Tu antivirus ha quitado la versión nueva de Core of Light, muy probablemente por una falsa alarma. Vuelves a tener la versión anterior, y tus guardados y figuras siguen intactos.%n%nPara tener la nueva: en Seguridad de Windows abre Protección antivirus y contra amenazas > Historial de protección, elige la entrada y después Acciones > Restaurar, y repite la actualización.
portuguese.UninstallTitle=Desinstalar o Core of Light
portuguese.UninstallIntro=O Core of Light será removido. O que mais você quer apagar?
portuguese.UninstallGames=Também os jogos (os seis jogos Recompiled e os discos configurados para eles)
portuguese.UninstallSaves=Saves, conquistas e perfis
portuguese.UninstallFigures=As figuras (Skylanders\Figures: níveis, ouro, chapéus)
portuguese.UninstallData=Imagens, texturas HD, backups dos saves e configurações do launcher
portuguese.UninstallKeep=O que não estiver marcado fica.
portuguese.AntivirusTookIt=Seu antivírus removeu a versão nova do Core of Light, muito provavelmente por um alarme falso. A versão que você tinha está de volta, e seus saves e suas figuras não foram alterados.%n%nPara ter a nova: na Segurança do Windows, abra Proteção contra vírus e ameaças > Histórico de proteção, escolha o item e depois Ações > Restaurar, e atualize de novo.
polish.UninstallTitle=Odinstaluj Core of Light
polish.UninstallIntro=Core of Light zostanie usunięty. Co jeszcze usunąć?
polish.UninstallGames=Także gry (wszystkie sześć gier Recompiled i przygotowane dla nich płyty)
polish.UninstallSaves=Zapisy, osiągnięcia i profile
polish.UninstallFigures=Figurki (Skylanders\Figures: poziomy, złoto, kapelusze)
polish.UninstallData=Obrazki, tekstury HD, kopie zapasowe zapisów i ustawienia launchera
polish.UninstallKeep=To, co nie jest zaznaczone, zostaje.
polish.AntivirusTookIt=Twój antywirus usunął nową wersję Core of Light, najpewniej to fałszywy alarm. Poprzednia wersja jest z powrotem, a twoje zapisy i figurki są nietknięte.%n%nAby mieć nową: w Zabezpieczeniach Windows otwórz Ochrona przed wirusami i zagrożeniami > Historia ochrony, wybierz ten wpis, potem Akcje > Przywróć, i zaktualizuj jeszcze raz.
swedish.UninstallTitle=Avinstallera Core of Light
swedish.UninstallIntro=Själva Core of Light tas bort. Vad mer ska tas bort?
swedish.UninstallGames=Spelen också (alla sex Recompiled-spelen och skivorna som lagts till för dem)
swedish.UninstallSaves=Sparfiler, prestationer och profiler
swedish.UninstallFigures=Figurerna (Skylanders\Figures: nivåer, guld, hattar)
swedish.UninstallData=Bilder, HD-texturer, säkerhetskopior av sparfiler och launcherns inställningar
swedish.UninstallKeep=Det som inte är ikryssat blir kvar.
swedish.AntivirusTookIt=Ditt antivirusprogram tog bort den nya versionen av Core of Light, troligen ett falskt larm. Versionen du hade innan är tillbaka, och dina sparfiler och figurer har inte rörts.%n%nFör att få den nya: öppna Virus- och hotskydd > Skyddshistorik i Windows-säkerhet, välj posten och sedan Åtgärder > Återställ, och uppdatera igen.
danish.UninstallTitle=Afinstaller Core of Light
danish.UninstallIntro=Selve Core of Light fjernes. Hvad skal ellers fjernes?
danish.UninstallGames=Også spillene (alle seks Recompiled-spil og de diske, der er føjet til dem)
danish.UninstallSaves=Gemte spil, præstationer og profiler
danish.UninstallFigures=Figurerne (Skylanders\Figures: niveauer, guld, hatte)
danish.UninstallData=Billeder, HD-teksturer, sikkerhedskopier af gemte spil og launcherens indstillinger
danish.UninstallKeep=Det, der ikke er sat flueben ved, bliver.
danish.AntivirusTookIt=Dit antivirusprogram fjernede den nye version af Core of Light, sandsynligvis en falsk alarm. Den version, du havde før, er tilbage, og dine gemte spil og figurer er ikke rørt.%n%nSådan får du den nye: åbn Virus- og trusselsbeskyttelse > Beskyttelsesoversigt i Windows Sikkerhed, vælg posten og derefter Handlinger > Gendan, og opdater igen.
norwegian.UninstallTitle=Avinstaller Core of Light
norwegian.UninstallIntro=Selve Core of Light fjernes. Hva mer skal fjernes?
norwegian.UninstallGames=Spillene også (alle de seks Recompiled-spillene og platene som er lagt til i dem)
norwegian.UninstallSaves=Lagringer, prestasjoner og profiler
norwegian.UninstallFigures=Figurene (Skylanders\Figures: nivåer, gull, hatter)
norwegian.UninstallData=Bilder, HD-teksturer, sikkerhetskopier av lagringer og innstillingene til launcheren
norwegian.UninstallKeep=Det som ikke er krysset av, blir liggende.
norwegian.AntivirusTookIt=Antivirusprogrammet ditt fjernet den nye versjonen av Core of Light, mest sannsynlig en falsk alarm. Versjonen du hadde før, er tilbake, og lagringene og figurene dine er ikke rørt.%n%nSlik får du den nye: åpne Virus- og trusselbeskyttelse > Beskyttelseslogg i Windows Sikkerhet, velg oppføringen og så Handlinger > Gjenopprett, og oppdater på nytt.
finnish.UninstallTitle=Poista Core of Lightin asennus
finnish.UninstallIntro=Core of Light poistetaan. Mitä muuta poistetaan?
finnish.UninstallGames=Myös pelit (kaikki kuusi Recompiled-peliä ja niihin lisätyt levyt)
finnish.UninstallSaves=Tallennukset, saavutukset ja profiilit
finnish.UninstallFigures=Figuurit (Skylanders\Figures: tasot, kulta, hatut)
finnish.UninstallData=Kuvat, HD-tekstuurit, tallennusten varmuuskopiot ja launcherin asetukset
finnish.UninstallKeep=Valitsematta jätetyt säilyvät.
finnish.AntivirusTookIt=Virustorjuntaohjelmasi poisti Core of Lightin uuden version, todennäköisesti väärä hälytys. Aiempi versiosi on palautettu, eikä tallennuksiisi ja figuureihisi ole koskettu.%n%nNäin saat uuden: avaa Windowsin suojauksessa Virusten ja uhkien torjunta > Suojaushistoria, valitse kohta ja sitten Toiminnot > Palauta, ja päivitä uudelleen.

[Files]
Source: "staging\{#MyAppExeName}"; DestDir: "{app}"; Flags: ignoreversion; BeforeInstall: KeepOldLauncher
; The Visual C++ runtime next to the exe (copied from the maintainer's Visual Studio install by
; the packaging script, redistributable under Microsoft's VC++ Redistributable license).
Source: "staging\*.dll"; DestDir: "{app}"; Flags: ignoreversion
; The fallback font where Windows' Segoe UI isn't there (Wine / Proton): Noto Sans, SIL Open Font
; License (fonts\OFL.txt).
Source: "staging\fonts\*"; DestDir: "{app}\fonts"; Flags: ignoreversion
; The notices of the code built into the exe (Dear ImGui, zstd, ZArchive; tools\package_installer.ps1).
Source: "staging\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion
; The online co-op add-on (Play together), a program of its own the launcher starts.
Source: "staging\coop\*"; DestDir: "{app}\coop"; Flags: ignoreversion skipifsourcedoesntexist
Source: "staging\games\*.exe"; DestDir: "{app}\games"; Flags: ignoreversion skipifsourcedoesntexist

[InstallDelete]
; The setups of an older version: the new ones replace them (FindSetup takes the highest version
; anyway, this only keeps the folder from growing).
Type: files; Name: "{app}\games\*Setup-*.exe"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{userdesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent
; An update the launcher started comes back by itself: keep_old.iss.

[UninstallDelete]
Type: files; Name: "{app}\{#MyAppExeName}.old"
Type: dirifempty; Name: "{app}\games"
; The launcher's own caches: the releases it knew, the setups it downloaded, the exports' scratch.
Type: filesandordirs; Name: "{localappdata}\CoreOfLight"
Type: filesandordirs; Name: "{%TEMP}\CoreOfLight"

[Code]
#include "keep_old.iss"

// --- Uninstall: what goes along (the owner's wish, 2026-10-23) -----------------------------------

var
  RemoveGames, RemoveSaves, RemoveFigures, RemoveData: Boolean;

// The six games: their setups' AppIds (games.cpp kGames) and their user data folders in Documents.
function GameAppId(I: Integer): String;
begin
  case I of
    0: Result := '{2B356600-5297-425A-A646-8498A7AAC307}';
    1: Result := '{1F12B332-CD84-471A-BE9F-7F3BFA614A6D}';
    2: Result := '{C3E00C3F-6CE0-4100-BD9B-13F9B4A8CCBA}';
    3: Result := '{9A774956-7256-4E2C-A3D6-418903FC71B6}';
    4: Result := '{44F04CDA-C049-4558-AAA6-25A6E7932D71}';
  else
    Result := '{3D80E212-E302-4422-9B7B-6AFAF712400E}';
  end;
end;

function GameDataFolder(I: Integer): String;
begin
  case I of
    0: Result := 'ssarecomp';
    1: Result := 'giantsrecomp';
    2: Result := 'swapforcerecomp';
    3: Result := 'trapteamrecomp';
    4: Result := 'superchargersrecomp';
  else
    Result := 'imaginatorsrecomp';
  end;
end;

// Their folders in the one data folder since 0.2.0-beta.3 (skylanders-portal data_folder.h).
function GameFolder(I: Integer): String;
begin
  case I of
    0: Result := 'Spyro''s Adventure';
    1: Result := 'Giants';
    2: Result := 'Swap Force';
    3: Result := 'Trap Team';
    4: Result := 'SuperChargers';
  else
    Result := 'Imaginators';
  end;
end;

// The data folder: the one the launcher wrote down for the games (%APPDATA%\Skylanders\
// data-folder.txt, UTF-8 with a byte order mark), else Documents\Skylanders.
function DataFolder: String;
var
  Lines: TArrayOfString;
begin
  Result := ExpandConstant('{userdocs}') + '\Skylanders';
  if LoadStringsFromFile(ExpandConstant('{userappdata}') + '\Skylanders\data-folder.txt', Lines) and
     (GetArrayLength(Lines) > 0) and (Trim(Lines[0]) <> '') then
    Result := RemoveBackslashUnlessRoot(Trim(Lines[0]));
end;

function AddBox(Form: TSetupForm; var Top: Integer; const Caption: String): TNewCheckBox;
begin
  Result := TNewCheckBox.Create(Form);
  Result.Parent := Form;
  Result.Left := ScaleX(20);
  Result.Top := Top;
  Result.Width := Form.ClientWidth - ScaleX(40);
  Result.Height := ScaleY(22);
  Result.Caption := Caption;
  Top := Top + ScaleY(30);
end;

// Asked first (not in a silent uninstall, which keeps everything): the choices, all off.
function InitializeUninstall: Boolean;
var
  Form: TSetupForm;
  Text: TNewStaticText;
  Games, Saves, Figures, Data: TNewCheckBox;
  OkButton, CancelButton: TNewButton;
  Top: Integer;
begin
  Result := True;
  if UninstallSilent then Exit;
  Form := CreateCustomForm(ScaleX(560), ScaleY(270), False, False);
  try
    Form.Caption := CustomMessage('UninstallTitle');
    Text := TNewStaticText.Create(Form);
    Text.Parent := Form;
    Text.Left := ScaleX(20);
    Text.Top := ScaleY(18);
    Text.Caption := CustomMessage('UninstallIntro');
    Top := ScaleY(54);
    Games := AddBox(Form, Top, CustomMessage('UninstallGames'));
    Saves := AddBox(Form, Top, CustomMessage('UninstallSaves'));
    Figures := AddBox(Form, Top, CustomMessage('UninstallFigures'));
    Data := AddBox(Form, Top, CustomMessage('UninstallData'));
    Text := TNewStaticText.Create(Form);
    Text.Parent := Form;
    Text.Left := ScaleX(20);
    Text.Top := Top + ScaleY(4);
    Text.Caption := CustomMessage('UninstallKeep');
    OkButton := TNewButton.Create(Form);
    OkButton.Parent := Form;
    OkButton.Caption := SetupMessage(msgButtonOK);
    OkButton.ModalResult := mrOk;
    OkButton.Default := True;
    OkButton.Width := ScaleX(100);
    OkButton.Height := ScaleY(26);
    OkButton.Top := Form.ClientHeight - ScaleY(42);
    OkButton.Left := Form.ClientWidth - ScaleX(230);
    CancelButton := TNewButton.Create(Form);
    CancelButton.Parent := Form;
    CancelButton.Caption := SetupMessage(msgButtonCancel);
    CancelButton.ModalResult := mrCancel;
    CancelButton.Cancel := True;
    CancelButton.Width := ScaleX(100);
    CancelButton.Height := ScaleY(26);
    CancelButton.Top := OkButton.Top;
    CancelButton.Left := Form.ClientWidth - ScaleX(120);
    if Form.ShowModal <> mrOk then begin
      Result := False;
      Exit;
    end;
    RemoveGames := Games.Checked;
    RemoveSaves := Saves.Checked;
    RemoveFigures := Figures.Checked;
    RemoveData := Data.Checked;
  finally
    Form.Free;
  end;
end;

// A game's own uninstaller, silently, then what it leaves in its folder: the disc it was given (its
// uninstaller keeps rom\ in a silent run), its logs and its settings file. The folder itself goes only
// when nothing else is in it: somebody can have typed D:\Games in the game's own setup.
// Inno's uninstaller hands over to a copy of itself, so the uninstall entry going away is what says it is done.
procedure UninstallGame(I: Integer);
var
  Key, Command, Folder: String;
  Code, Waited: Integer;
begin
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + GameAppId(I) + '_is1';
  if not RegQueryStringValue(HKCU, Key, 'UninstallString', Command) then Exit;
  RegQueryStringValue(HKCU, Key, 'InstallLocation', Folder);
  if Exec(RemoveQuotes(Command), '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, Code) then begin
    Waited := 0;
    while RegKeyExists(HKCU, Key) and (Waited < 120) do begin
      Sleep(500);
      Waited := Waited + 1;
    end;
  end;
  // The game is still installed (its uninstaller failed or was closed): it keeps its disc.
  if RegKeyExists(HKCU, Key) then Exit;
  if Folder = '' then Exit;
  Folder := RemoveBackslashUnlessRoot(Folder);
  // Plain names: a game put straight into a shared folder must not take somebody else's `rom` or logs along.
  if FileExists(Folder + '\rom\default.xex') then DelTree(Folder + '\rom', True, True, True);
  DelTree(Folder + '\logs\*recomp*', False, True, False);
  RemoveDir(Folder + '\logs');
  DelTree(Folder + '\*recomp.toml', False, True, False);
  RemoveDir(Folder);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  I: Integer;
  Docs, Skylanders, Pointer: String;
begin
  if CurUninstallStep <> usPostUninstall then Exit;
  Docs := ExpandConstant('{userdocs}');
  Skylanders := DataFolder;
  Pointer := ExpandConstant('{userappdata}') + '\Skylanders\data-folder.txt';
  if RemoveGames then
    for I := 0 to 5 do UninstallGame(I);
  if RemoveSaves then begin
    // The games' folders in the data folder, and the old ones in Documents if they are still there.
    for I := 0 to 5 do begin
      DelTree(Skylanders + '\' + GameFolder(I), True, True, True);
      DelTree(Docs + '\' + GameDataFolder(I), True, True, True);
    end;
    DelTree(Skylanders + '\Profiles', True, True, True);
  end;
  if RemoveFigures then DelTree(Skylanders + '\Figures', True, True, True);
  if RemoveData then begin
    DelTree(Skylanders + '\Pictures', True, True, True);
    DelTree(Skylanders + '\Textures', True, True, True);
    DelTree(Skylanders + '\Backups', True, True, True);
    DeleteFile(Skylanders + '\coreoflight.toml');
    DeleteFile(Skylanders + '\playtime.txt');
  end;
  RemoveDir(Skylanders);  // only when nothing is left in it
  // Nothing left in a data folder picked elsewhere: the note that told the games goes too.
  if not DirExists(Skylanders) and FileExists(Pointer) then begin
    DeleteFile(Pointer);
    RemoveDir(ExtractFileDir(Pointer));
  end;
end;
