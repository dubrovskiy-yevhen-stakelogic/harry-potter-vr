@echo off
setlocal
rem Meta Quest Link / Air Link (Meta Horizon Link app).
set "XR_RUNTIME_JSON="
set "HPVR_XR_RUNTIME=meta"
"%~dp0pcvr\HarryPotterVR.exe" %*
if errorlevel 1 pause
