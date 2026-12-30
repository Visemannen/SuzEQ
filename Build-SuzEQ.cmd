@echo off
setlocal
pushd "%~dp0" || exit /b 1
python -B tests\verify_inputs.py || goto failed
cmake --preset windows-vs2026 || goto failed
cmake --build --preset vst3 -- /nr:false || goto failed
echo Built %CD%\out\plugin\SuzEQ_artefacts\Release\VST3\SuzEQ.vst3
popd
exit /b 0
:failed
echo Build failed. Review the first error above.
popd
exit /b 1
