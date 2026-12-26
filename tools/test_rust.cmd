@echo off
setlocal
rem Run from an MSVC Developer Command Prompt, with cargo on PATH.
pushd "%~dp0.."
cargo build --manifest-path firmware-src\rust-scout\Cargo.toml --release --locked --offline
if errorlevel 1 goto failed
if not exist build-rust-host mkdir build-rust-host
for %%T in (clock battery occupancy scout navigation spectrum indicator composite digital link_timing drfsr remote_id rid_full fleet_storage jamming sightings hunt) do (
 cl /nologo /std:c11 /O2 /W3 /DSCOUT_RUST_CORE /Ifirmware-src\tests\scout\stubs /Ifirmware-src\components\cyd_c5\include /Fe:build-rust-host\test_%%T.exe /Fo:build-rust-host\test_%%T.obj firmware-src\tests\scout\test_%%T.c firmware-src\rust-scout\target\release\signal_scout_core.lib
 if errorlevel 1 goto failed
 if not errorlevel 0 goto failed
 build-rust-host\test_%%T.exe
 if errorlevel 1 goto failed
 if not errorlevel 0 goto failed
)
popd
exit /b 0
:failed
popd
exit /b 1
