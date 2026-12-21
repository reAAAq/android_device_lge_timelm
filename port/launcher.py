#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Inflate the two bundled OPPO launcher extensions in their own contexts."""
from pathlib import Path
import sys

path = Path(sys.argv[1]) / "com/oppo/launcher/LauncherAppWidgetHostView.smali"
text = path.read_text()
if ".super Landroid/appwidget/AppWidgetHostView;" not in text or " getDefaultView()" in text:
    raise SystemExit("Unexpected OPPO widget host")
# The two layouts contain custom Java views. Limit this to the signed
# read-only system APKs and their manifest layouts. Never use a layout
# or a code path supplied by a RemoteViews update. Keep the Android
# filter in place for all regular widget hosts and remote updates.
path.write_text(text + """
.method protected getDefaultView()Landroid/view/View;
    .locals 6
    :try_start
    invoke-virtual {p0}, Landroid/appwidget/AppWidgetHostView;->getAppWidgetInfo()Landroid/appwidget/AppWidgetProviderInfo;
    move-result-object v0
    if-eqz v0, :standard
    iget-object v1, v0, Landroid/appwidget/AppWidgetProviderInfo;->provider:Landroid/content/ComponentName;
    invoke-virtual {v1}, Landroid/content/ComponentName;->getPackageName()Ljava/lang/String;
    move-result-object v1
    const-string v2, "com.oppo.widget.smallweather"
    invoke-virtual {v2, v1}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z
    move-result v2
    if-eqz v2, :album
    const-string v2, "/system/app/OppoSmallWeatherWidget.apk"
    goto :verify
    :album
    const-string v2, "com.oppo.widget.moodalbum"
    invoke-virtual {v2, v1}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z
    move-result v2
    if-eqz v2, :standard
    const-string v2, "/system/app/OppoPrivateMoodAlbum.apk"
    :verify
    invoke-virtual {p0}, Landroid/view/View;->getContext()Landroid/content/Context;
    move-result-object v3
    invoke-virtual {v3}, Landroid/content/Context;->getPackageManager()Landroid/content/pm/PackageManager;
    move-result-object v4
    const-string v5, "com.oppo.launcher"
    invoke-virtual {v4, v5, v1}, Landroid/content/pm/PackageManager;->checkSignatures(Ljava/lang/String;Ljava/lang/String;)I
    move-result v5
    if-nez v5, :standard
    const/4 v5, 0x0
    invoke-virtual {v4, v1, v5}, Landroid/content/pm/PackageManager;->getApplicationInfo(Ljava/lang/String;I)Landroid/content/pm/ApplicationInfo;
    move-result-object v4
    iget-object v5, v4, Landroid/content/pm/ApplicationInfo;->sourceDir:Ljava/lang/String;
    invoke-virtual {v2, v5}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z
    move-result v5
    if-eqz v5, :standard
    iget v5, v4, Landroid/content/pm/ApplicationInfo;->flags:I
    and-int/lit8 v5, v5, 0x1
    if-eqz v5, :standard
    const/4 v5, 0x7
    invoke-virtual {v3, v1, v5}, Landroid/content/Context;->createPackageContext(Ljava/lang/String;I)Landroid/content/Context;
    move-result-object v3
    invoke-virtual {v3}, Landroid/content/Context;->getPackageCodePath()Ljava/lang/String;
    move-result-object v5
    invoke-virtual {v2, v5}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z
    move-result v5
    if-eqz v5, :standard
    invoke-static {v3}, Landroid/view/LayoutInflater;->from(Landroid/content/Context;)Landroid/view/LayoutInflater;
    move-result-object v3
    iget v0, v0, Landroid/appwidget/AppWidgetProviderInfo;->initialLayout:I
    const/4 v5, 0x0
    invoke-virtual {v3, v0, p0, v5}, Landroid/view/LayoutInflater;->inflate(ILandroid/view/ViewGroup;Z)Landroid/view/View;
    move-result-object v0
    const-string v2, "TimelmWidget"
    invoke-static {v2, v1}, Landroid/util/Log;->i(Ljava/lang/String;Ljava/lang/String;)I
    :try_end
    .catch Ljava/lang/Exception; {:try_start .. :try_end} :failed
    return-object v0
    :failed
    move-exception v0
    const-string v1, "TimelmWidget"
    const-string v2, "Unable to inflate built-in plug-in"
    invoke-static {v1, v2, v0}, Landroid/util/Log;->w(Ljava/lang/String;Ljava/lang/String;Ljava/lang/Throwable;)I
    :standard
    invoke-super {p0}, Landroid/appwidget/AppWidgetHostView;->getDefaultView()Landroid/view/View;
    move-result-object v0
    return-object v0
.end method
""")
