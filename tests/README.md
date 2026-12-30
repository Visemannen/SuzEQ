# Checking SuzEQ

Use the [Windows build instructions](../README.md) and run these commands from the repository root.

~~~powershell
python -B tests/verify_inputs.py
python -B tests/run.py --strict
~~~

The first command verifies the bundled JUCE manifest, selected distribution inputs, component notices and the 42 topics and 143 steps in the English guide.

The second runs Python unit tests, checks reference data and builds the VST3, standalone target, test host and processor tests. It exercises audio processing, automation, editor behaviour, recovery, WAV inspection, VST3 transport, two class IDs and 154 parameter rows. No DAW, recordings or older plug-in installations are required.

The [parameter table](../audit/parameters.tsv) and [response data](reference/response.txt) define the compatibility checks. The four v1 scene files are generated plug-in states with synthetic EQ settings. They contain no audio. The tests distinguish intentional corrections to older responses from regressions.

See `out/reports/candidate/summary.json` for the host results. To check a copy extracted by the package script, pass `--bundle` with the path to its SuzEQ.vst3 directory under out. The runner first compares both bundle files with the current build.

