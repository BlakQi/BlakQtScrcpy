# Repository Guidelines

## Project Structure & Module Organization

This repository is a Qt/CMake desktop project based on QtScrcpy. The main application source lives in `QtScrcpy/`, with UI forms and window logic under `QtScrcpy/ui/`, shared widgets in `QtScrcpy/uibase/`, utility code in `QtScrcpy/util/`, and core device/ADB logic in `QtScrcpy/QtScrcpyCore/`. Runtime assets are stored in `QtScrcpy/res/`, key mappings in `keymap/`, default configuration in `config/`, and documentation/screenshots in `docs/` and `screenshot/`. Build outputs are local-only and ignored: `output/`, `publish/`, and `ci/build_temp*`.

## Build, Test, and Development Commands

Configure and build locally with CMake:

```powershell
cmake -S . -B ci/build_temp/win-x64-release -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build ci/build_temp/win-x64-release --config Release --parallel
```

The Windows executable is emitted to `output/x64/Release/调试专用版V1.2.exe`. The GitHub Actions workflow `.github/workflows/windows.yml` builds the Windows x64 package and publishes the `latest` release. Use `ci/win/build_for_win.bat` only when matching the existing CI environment variables.

## Coding Style & Naming Conventions

Code is C++/Qt. Follow the existing style: 4-space indentation, braces on the same line, Qt signal/slot naming, and member variables prefixed with `m_`. UI callback slots use Qt Designer naming, for example `on_installApkBtn_clicked()`. Keep edits narrowly scoped and prefer existing helpers such as `Config`, `AdbProcess`, and `IDeviceManage`. The project includes `.clang-format`; use it for broad formatting, but avoid unrelated churn.

## Testing Guidelines

There is no formal unit test suite in this fork. Validate changes by building Release successfully and manually testing the affected workflow, such as wireless ADB connect, remote toolbar behavior, file upload/download, APK install, and clipboard actions. For UI changes, test both normal and small-screen window sizes.

## Commit & Pull Request Guidelines

Current history uses short imperative commit messages, for example `Add lockable draggable remote toolbar` and `Add automatic Windows release workflow`. Keep commits focused. Pull requests should include a concise description, affected UI/workflows, build result, and screenshots or screen recordings for visible UI changes.

## Security & Configuration Tips

Do not commit personal access tokens, local build folders, generated zips, or machine-specific config. Prefer the system/running `adb.exe` before bundled ADB to avoid disconnecting existing wireless devices. Keep GitHub release automation under `GITHUB_TOKEN` permissions only.
