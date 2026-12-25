@echo off
setlocal
rem Virtual Desktop (VDXR). Connect through Virtual Desktop first.
set "XR_RUNTIME_JSON="
set "HPVR_XR_RUNTIME=vdxr"
"%~dp0pcvr\HarryPotterVR.exe" %*
if errorlevel 1 pause
