# SPDX-License-Identifier: Apache-2.0
"""Expected Android identities for MiCode's ics build/miuiapps.mk."""
MANIFEST = """
MiuiHome com.miui.home
MiuiSystemUI com.android.systemui
Settings com.android.settings
ThemeManager com.android.thememanager
SettingsProvider com.android.providers.settings
Provision com.android.provision
PackageInstaller com.android.packageinstaller
VpnDialogs com.android.vpndialogs
Bluetooth com.android.bluetooth
LatinIME com.android.inputmethod.latin
QuickSearchBox com.android.quicksearchbox
DownloadProvider com.android.providers.downloads
DownloadProviderUi com.android.providers.downloads.ui
MediaProvider com.android.providers.media
Contacts com.android.contacts
ContactsProvider com.android.providers.contacts
Phone com.android.phone
Stk com.android.stk
TelephonyProvider com.android.providers.telephony
Mms com.android.mms
AntiSpam com.miui.antispam
TelocationProvider com.miui.providers.telocation
Calendar com.android.calendar
CalendarProvider com.android.providers.calendar
Browser com.android.browser
Calculator com.android.calculator2
DeskClock com.android.deskclock
Email com.android.email
Exchange com.android.exchange
SoundRecorder com.android.soundrecorder
Music com.miui.player
MiuiGallery com.miui.gallery
MiuiVideoPlayer com.miui.videoplayer
AirkanPhoneService com.duokan.airkan.phone
FileExplorer com.android.fileexplorer
MiuiCompass com.miui.compass
Notes com.miui.notes
WeatherProvider com.miui.providers.weather
DataHubProvider com.miui.providers.datahub
NetworkLocation com.baidu.map.location
NetworkAssistant com.wali.miui.networkassistant
Backup com.miui.backup
BugReport com.miui.bugreport
GuardProvider com.tencent.tmsprovider
LBESEC_MIUI com.lbe.security.miui
CloudService com.miui.cloudservice
XiaomiServiceFramework com.xiaomi.xmsf
SuperMarket com.xiaomi.market
Updater com.android.updater
ChromeBookmarksSyncAdapter com.google.android.syncadapters.bookmarks
GoogleBackupTransport com.google.android.backup
GoogleCalendarSyncAdapter com.google.android.syncadapters.calendar
GoogleContactsSyncAdapter com.google.android.syncadapters.contacts
GoogleLoginService com.google.android.gsf.login
GooglePartnerSetup com.google.android.partnersetup
GoogleServicesFramework com.google.android.gsf
"""
APPS = dict(line.split() for line in MANIFEST.strip().splitlines())
if len(APPS) != 56 or len(set(APPS.values())) != len(APPS):
    raise ValueError('Duplicated or missing PatchROM package')


if __name__ == '__main__':
    print('\n'.join(sorted(APPS.values())))
