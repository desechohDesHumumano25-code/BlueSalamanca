"""Eligibility only. Explicit user selection remains mandatory."""
from pathlib import PureWindowsPath
import re
SYSTEM_EXE={
 "explorer.exe","dwm.exe","winlogon.exe","logonui.exe","csrss.exe","smss.exe",
 "services.exe","lsass.exe","sihost.exe","taskhostw.exe","systemsettings.exe",
 "searchhost.exe","searchapp.exe","startmenuexperiencehost.exe","shellexperiencehost.exe",
 "lockapp.exe","securityhealthsystray.exe","consent.exe","taskmgr.exe",
 "fontdrvhost.exe","ctfmon.exe","textinputhost.exe","openwith.exe","credentialuibroker.exe"
}
SYSTEM_CLASSES={"progman","workerw","shell_traywnd","shell_secondarytraywnd",
 "credential dialog xaml host","#32769"}
def eligible(*,hwnd,pid,own_pid,fixture_hwnd,visible,minimized,cloaked,top_level,
             shell,normal,secure,same_user,privileged,exe,cls,title):
    if not (hwnd and pid and visible and not minimized and not cloaked and top_level
            and not shell and normal and secure and same_user and not privileged):return False
    if pid==own_pid:return hwnd==fixture_hwnd and bool(title.strip())
    if not title.strip() or not exe:return False
    name=PureWindowsPath(exe).name.casefold()
    # Explorer itself is conservatively excluded; this experiment supports app windows.
    if name in SYSTEM_EXE or cls.casefold() in SYSTEM_CLASSES:return False
    if re.search(r"(?:^|[^\w])(?:privado|familia[_ -]amigos)(?:$|[^\w])",title.casefold()):return False
    return True
