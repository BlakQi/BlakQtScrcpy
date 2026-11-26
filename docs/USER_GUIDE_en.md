# Debug Edition V1.2 User Guide

[简体中文](USER_GUIDE_zh.md) | [Project Overview](../README.md)

This application is a modified version of [QtScrcpy](https://github.com/barry-ran/QtScrcpy), with Android mirroring, remote control, LAN ADB scanning, and app installation. Device names, addresses, and package filenames in this guide are examples.

## 1. Start and Select a Language

Extract the complete release package and run `调试专用版V1.2.exe`. Keep the accompanying DLLs, `adb.exe`, `scrcpy-server`, and configuration folder alongside the application.

Use **Language** next to **Use Simple Mode** at the top left to select **简体中文** or **English**. The interface updates immediately and remembers your choice. Simple Mode hides the detailed settings on the right. Turn it off when entering a wireless address or scanning a network.

![Main window: language selector, USB connection, device list, and wireless controls](image/guide/connect-en_US.png)

Red outlines mark the main controls. `Demo - 192.168.50.20:5555` is a sample entry, not confirmation that your device is connected.

## 2. Connect over USB

1. Enable **Developer options** and **USB debugging** on Android. Connect the device with a USB data cable.
2. Unlock Android and accept **Allow USB debugging?** for this computer. Install the manufacturer's ADB driver if Windows does not recognize the device.
3. Click **refresh devices** in the USB section and confirm that your device appears.
4. Double-click the target in the device list to open its remote screen. Alternatively, select its **device serial** and click **start server**.

**USB Connect** attempts to start mirroring the first USB device. With multiple devices, double-click the required entry to choose a specific target.

## 3. Connect by IP or Hostname

The device must already expose an ADB TCP port, and that address must be reachable from your computer. Joining the same Wi-Fi network does not enable ADB automatically.

1. Turn off Simple Mode and locate **Wireless** at the bottom right.
2. Enter an address such as `192.168.50.20`, then the device's actual ADB port, commonly `5555`.
3. Click **wireless connect**, then **refresh devices**.
4. Double-click `192.168.50.20:5555` in the list to start mirroring.

You can also enter `192.168.50.20:5555` directly in the address box. `baidu.com:5555` illustrates hostname syntax only: replace it with your own reachable ADB host. `baidu.com` is not an ADB service.

To enable TCP ADB on a USB-connected, authorized device, use **get device IP**, **start adbd**, and **wireless connect**, or use **WIFI Connect** for the USB-to-wireless workflow. Switching `adbd` to TCP mode can briefly interrupt its USB debugging session. If the device already accepts IP connections, use **wireless connect** directly.

## 4. Scan a LAN Segment

![Scan dialog: network segment, port, progress, and results](image/guide/scan-en_US.png)

1. Click **Scan** in the Wireless section.
2. Enter a segment such as `192.168.50.*` and the ADB port.
3. Click **Start Scan**. Progress updates while discovered devices appear in the results. The dialog remains open after completion.
4. Return to the main window, refresh devices, and double-click your target.

Accepted inputs include `192.168.50.*`, `192.168.50.0/24`, `192.168.50`, and a single IP. The wildcard example attempts `.2` through `.254` concurrently. Scanning checks the supplied port; it does not enable ADB on devices or perform Android wireless-debugging pairing.

**wireless disconnect** targets the address currently entered. **Disconnect All** disconnects wireless devices in the current list.

## 5. Install an APK from the Sidebar

Connect to the target and wait for its remote screen to appear. The right-hand toolbar contains **install app**, represented by a downward arrow immediately above the folder icon. Hover over the icon to check its tooltip.

![Install app button and package selection example](image/guide/install-en_US.png)

The file picker is an illustration; the native Windows picker may look different and follow your operating system's language. `example.apk111` is only an example filename.

1. Click **install app** in the target device's remote window.
2. Select the installation file on your PC and click **Open** in the file picker.
3. Wait for the result in the main window's log. If ADB reports `Success`, confirm the app on Android.

Files may use `.apk`, `.apk111`, or another extension. The application copies non-`.apk` files to a temporary `.apk` file on the PC before installation, keeping the original filename unchanged. The content must still be a valid standalone APK. Renaming a ZIP, XAPK, APKS, or ordinary file does not convert it into one.

## 6. Install by Dragging a File

1. Select the package in Windows File Explorer.
2. Drag it **inside the target device's remote screen**, then release the mouse.
3. Wait for the installation result in the log. The receiving remote window determines which device gets the request.

![Drag-and-drop installation diagram](image/guide/drop-en_US.png)

This is a workflow diagram showing the drop area. Dropping a folder pushes files to the device; it does not install every APK inside that folder.

## 7. Troubleshooting

| Symptom | What to Check |
| --- | --- |
| Empty device list | Check the USB cable, authorization, and driver. For wireless devices, check the address and ADB port, connect, then refresh. |
| `unauthorized` | Unlock Android, accept USB debugging authorization, and refresh. |
| `offline` | Confirm the device is online, disconnect that wireless address, then reconnect it. |
| Hostname cannot resolve | Check spelling, DNS, and whether the hostname resolves to a reachable device address. |
| Scan finds nothing | Check the segment, port, routing, and whether TCP ADB is enabled. |
| Installation fails | Read the full `INSTALL_FAILED_...` error; check signatures, versions, Android compatibility, free space, and package integrity. |
| Dragging is blocked | Run File Explorer and the application at the same privilege level, or select the file through **install app**. |

Keep the complete installation error when investigating a failure. Updating an existing application usually requires matching signatures. Avoid uninstalling an application that contains important data without backing it up.
