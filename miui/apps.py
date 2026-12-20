# SPDX-License-Identifier: Apache-2.0
"""Application manifest for the pinned MIUI V4 distribution."""
from collections import namedtuple

App = namedtuple('App', 'source package certificate module overrides')
# Source basename, Android package, signing key, CM packages replaced.
# Keep existing shared UID certificates when upgrading the engineering build.
# A dash in the last column means that the package is new on this device.
MANIFEST = """
MiuiHome com.miui.home platform Trebuchet Launcher2
MiuiSystemUI com.android.systemui platform SystemUI
Settings com.android.settings platform Settings
ThemeManager com.android.thememanager platform ThemeManager ThemeChooser
SettingsProvider com.android.providers.settings platform SettingsProvider
Provision com.android.provision platform Provision
PackageInstaller com.android.packageinstaller platform PackageInstaller
VpnDialogs com.android.vpndialogs platform VpnDialogs
Bluetooth com.android.bluetooth platform Bluetooth
LatinIME com.android.inputmethod.latin shared LatinIME
QuickSearchBox com.android.quicksearchbox shared QuickSearchBox
DownloadProvider com.android.providers.downloads media DownloadProvider
DownloadProviderUi com.android.providers.downloads.ui media DownloadProviderUi
MediaProvider com.android.providers.media media MediaProvider
Contacts com.android.contacts shared Contacts
ContactsProvider com.android.providers.contacts shared ContactsProvider
Phone com.android.phone platform Phone
Stk com.android.stk platform Stk
TelephonyProvider com.android.providers.telephony platform TelephonyProvider
Mms com.android.mms platform Mms
AntiSpam com.miui.antispam platform -
TelocationProvider com.miui.providers.telocation platform -
Calendar com.android.calendar testkey Calendar
CalendarProvider com.android.providers.calendar testkey CalendarProvider
Browser com.android.browser testkey Browser
Calculator com.android.calculator2 testkey Calculator
DeskClock com.android.deskclock testkey DeskClock
Email com.android.email testkey Email
Exchange com.android.exchange testkey Exchange
SoundRecorder com.android.soundrecorder testkey SoundRecorder
Music com.miui.player testkey Apollo Music
MiuiGallery com.miui.gallery testkey Gallery2
MiuiVideoPlayer com.miui.videoplayer testkey -
AirkanPhoneService com.duokan.airkan.phone testkey -
FileExplorer com.android.fileexplorer testkey -
MiuiCompass com.miui.compass testkey -
Notes com.miui.notes testkey -
WeatherProvider com.miui.providers.weather testkey -
DataHubProvider com.miui.providers.datahub testkey -
NetworkLocation com.baidu.map.location testkey NetworkLocation
NetworkAssistant com.wali.miui.networkassistant platform -
Backup com.miui.backup platform -
BugReport com.miui.bugreport platform -
GuardProvider com.tencent.tmsprovider testkey -
LBESEC_MIUI com.lbe.security.miui platform -
CloudService com.miui.cloudservice platform -
XiaomiServiceFramework com.xiaomi.xmsf platform -
SuperMarket com.xiaomi.market platform -
Updater com.android.updater platform Updater
"""

# Google account, transport and sync packages are an independent bundle.
GOOGLE = {'ChromeBookmarksSyncAdapter', 'GoogleBackupTransport',
          'GoogleCalendarSyncAdapter', 'GoogleContactsSyncAdapter',
          'GoogleLoginService', 'GooglePartnerSetup', 'GoogleServicesFramework'}


def catalog():
    aliases = {'Settings': 'MiuiSettings', 'ThemeManager': 'MiuiThemes'}
    for line in MANIFEST.strip().splitlines():
        source, package, key, *replaces = line.split()
        module = aliases.get(source, source if source.startswith('Miui') else 'MiuiV4' + source)
        yield App(source, package, key, module, () if replaces == ['-'] else tuple(replaces))


APPS = tuple(catalog())
for field in ['source', 'package', 'module']:
    if len({getattr(app, field) for app in APPS}) != 49:
        raise ValueError('Duplicated or missing MIUI ' + field)
