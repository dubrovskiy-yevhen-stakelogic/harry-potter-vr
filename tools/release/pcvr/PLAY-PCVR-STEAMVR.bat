@echo off
setlocal
rem SteamVR / Steam Link. Start SteamVR first.
set "XR_RUNTIME_JSON="
set "HPVR_XR_RUNTIME=steamvr"
"%~dp0pcvr\HarryPotterVR.exe" %*
if errorlevel 1 pause
