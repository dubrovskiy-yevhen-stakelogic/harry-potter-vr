@echo off
setlocal
rem Automatic: running SteamVR first, otherwise the Windows default OpenXR runtime.
set "HPVR_XR_RUNTIME=auto"
"%~dp0pcvr\HarryPotterVR.exe" %*
if errorlevel 1 pause
