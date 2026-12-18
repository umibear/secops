# What the SecOps AppImage carries

SecOps itself is under the MIT license (`LICENSE`). Its source includes no
third-party code. The AppImage also carries the libraries SecOps runs on, so
that it starts on a desktop that has none of them installed. They are separate
files, unmodified, each under its own license.

## Qt @QT_VERSION@

Qt Core, GUI, Network, QML, Quick, Quick Controls, D-Bus, SQL, SVG and Wayland
Client, with their plugins. Copyright (C) The Qt Company Ltd. and other
contributors.

Used under the GNU Lesser General Public License, version 3. The text is in
`third-party/LGPL-3.0.txt`, and the GNU General Public License it builds on in
`third-party/GPL-3.0.txt`.

These are The Qt Company's own builds, unchanged. Their source is at
<https://download.qt.io/archive/qt/>, under the version above.

Qt is linked dynamically, so it can be replaced: unpack the image with
`./SecOps-*.AppImage --appimage-extract`, put another build of the Qt libraries
in `squashfs-root/usr/lib`, and run `squashfs-root/AppRun`.

Qt's SQL plugin includes SQLite, which is in the public domain.

## ICU 73

The Unicode libraries Qt is built with. Copyright (C) Unicode, Inc. and others.
The license is in `third-party/ICU.txt`.

## System libraries

The other libraries under `usr/lib` come from Ubuntu's packages, each with its
copyright file under `usr/share/doc/<package>/copyright` in the image.
