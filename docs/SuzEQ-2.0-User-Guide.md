# SuzEQ 2.0 User Guide

Open **?** for Quick Help or choose **Settings → User Guide**. Search for a topic and choose **Show me** to follow along. The tour leaves your sound untouched. Close it to try a step. Turn off **Hover tips** in Settings if you prefer a quiet workspace.

## A first listen

Start with a stereo track at a comfortable volume. Click **+ New snapshot** to make a copy. Close the list, then double-click the graph near 6 kHz. Choose **Bell**. Set **Gain** to −2 dB and **Q** to 1. Click the point once to choose a channel.

| Choice | What changes | What to listen for |
|---|---|---|
| Stereo | Both channels | The overall brightness |
| Mid | The sum of left and right | A voice that sounds centred |
| Side | The difference between left and right | The brightness of a wide reverb tail |

If the same voice plays identically on both sides, subtracting it leaves silence. Try **Side** with **Solo** held down. Silence is normal on identical channels. A sound only on the left contributes to both Mid and Side. You cannot isolate a singer just by choosing Mid.

Release **Solo** before judging the result. Compare your two snapshots with the double arrow. Listen to the whole mix and keep the smaller change if unsure.

![Channel selection beside point 12 and different Mid and Side curves](visual-20/channels.png)

In this example, the solid line shows Side. A different band cuts Mid. Watch the legend when you move a point or compare snapshots.

## Find a task

**Quick starts**

[Compare two sounds](#topic-compare) · [Tame a ringing note](#topic-ring) · [Add air to a vocal](#topic-air) · [Mid/Side basics](#topic-ms) · [Soften wide reverb](#topic-width) · [Band Solo](#topic-solo)

**EQ & filters**

[Edit the EQ graph](#topic-graph) · [Select or bypass a band](#topic-bands) · [Frequency](#topic-freq) · [Band gain](#topic-gain) · [Q and bandwidth](#topic-q) · [Channel per band](#topic-channels) · [What Solo plays](#topic-listen) · [Read a narrow band](#topic-detail) · [Bell](#topic-bell) · [Low Cut & High Cut](#topic-cuts) · [Low & High Shelf](#topic-shelf) · [Notch](#topic-notch) · [Band Pass](#topic-bp) · [Tilt](#topic-tilt)

**Snapshots & presets**

[Snapshots A-Z](#topic-slots) · [Lock, copy or remove](#topic-manage) · [Load a preset](#topic-load) · [Save or delete a preset](#topic-save) · [Reset one snapshot](#topic-flat)

**Saturation**

[Add saturation](#topic-sat) · [Drive & Asymmetry](#topic-drive) · [Mix & Wet level](#topic-mix) · [Saturation order](#topic-order)

**Analyzer & output**

[Read the spectrum](#topic-analyzer) · [Changes](#topic-changes) · [Match level](#topic-match) · [Oversampling](#topic-os) · [Output level](#topic-out)

**Workflow**

[Shortcuts & undo](#topic-keys) · [Automation & recall](#topic-host) · [Skins & window size](#topic-skin) · [Edit history](#topic-historyGuide) · [Recovered projects](#topic-recover) · [Choose your help](#topic-guide) · [What gets saved](#topic-files) · [About SuzEQ](#topic-about)

## Quick starts

<a id="topic-compare"></a>

### Compare two sounds

Hover over the other snapshot to see its EQ as a dashed line. Click to listen. Use the arrows to choose snapshots.

1. **Make a copy** — Click + New snapshot to copy the active sound to the first free letter. Snapshots opens with your copy selected. Click Snapshots again to close the list.
2. **Change one thing** — On the copy, select a Bell band. Try a small boost with Gain.
3. **Listen in context** — Loop a phrase and click the double arrow to switch between slots 1 and 2.
4. **Keep your favourite** — Select the version you like. Choose Save preset to add it to your presets.

> A snapshot belongs to this song. A preset lets you reuse one sound in another song.

<a id="topic-ring"></a>

### Tame a ringing note

Use a narrow Bell cut to soften a whistle without dulling the whole track.

1. **Add a band** — Double-click near the ringing frequency, just below the zero line.
2. **Choose Bell** — Use a Bell for a gentle reduction. A Notch can cut much deeper.
3. **Focus the cut** — Raise Q to narrow the affected range. Move Frequency until the ring recedes.
4. **Check the result** — Click ON to bypass the band. Switch it back on and listen for lost detail.

> Start with a small cut. Check the result in the full mix.

<a id="topic-air"></a>

### Add air to a vocal

A high shelf can lift the top end without pushing the entire vocal forward.

1. **Protect your take** — Click + New snapshot to work on a copy.
2. **Add a band** — Double-click near 10 kHz on the zero line.
3. **Select High Shelf** — Try a lift of about 1 dB. Move Frequency to adjust how far down the lift reaches.
4. **Check the mix** — Switch between the two snapshots while the singer is playing.

> Compare at a similar volume. Listen for sharp S sounds.

<a id="topic-ms"></a>

### Mid/Side basics

Mid is what you hear when left and right are added. Side is what remains when one is subtracted from the other.

1. **Imagine a voice** — A voice at the same level and in phase in both speakers is entirely Mid. Identical channels have no Side.
2. **Hear the difference** — Wide reverb often has Side content. Select Side to change only the difference between the speakers in this band.
3. **Keep the width** — Choose Mid to adjust the centre while leaving the Side signal alone. A sound in one speaker contributes to both.
4. **Work on both** — Stereo applies this band equally to both channels. Start here when you want to change the overall tone.

> A voice and its reverb can both be present in Mid and Side. These controls cannot separate instruments.

![The Mid/Side basics walkthrough](visual-20/guide.png)

<a id="topic-width"></a>

### Soften wide reverb

Try a small Side cut on a stereo recording with a centred voice and bright, wide reverb.

1. **Make a safe copy** — Click + New snapshot. You can switch back to the original at any time.
2. **Add a gentle cut** — Double-click an empty area near 6 kHz, just below the zero line. Select Bell and set Gain to -2 dB and Q to 1.
3. **Choose Side** — Click the new point once. Choose Side. Only this band changes its channel. Listen for a softer reverb tail.
4. **Compare in context** — Switch between the two snapshots. Check the voice and the space around it. Keep the smaller change if unsure.

> Compare at similar levels. If nothing changes, the two channels may be identical in that range.

<a id="topic-solo"></a>

### Band Solo

Listen to the incoming frequencies around one band. This helps you find a whistle or a harsh sound.

1. **Pick a point** — Click a band point to open its controls. Click again or press Escape to close them. A drag edits the band.
2. **Hold to listen** — Hold Solo, or hold Enter with Solo focused. Mid or Side plays in both ears so you can hear it clearly.
3. **Sweep carefully** — Drag Solo left or right to try a frequency. Release to keep it. Escape cancels. Holding still writes no automation.
4. **Narrow the search** — For a Bell, increase Q for a narrower listening range. Release Solo to judge the result in the full mix.

> Release before recording or real-time export. Offline rendering ignores Solo. Solo is temporary and is never saved.

![Side audition while sweeping in the compact view](visual-20/solo.png)

## EQ & filters

<a id="topic-graph"></a>

### Edit the EQ graph

Double-click empty space to enable a band. Click its point for Mid, Side and Solo. Up to 24 bands can be active.

1. **Move a point** — Drag sideways for frequency. The dashed curve shows where you started. If gain is outside the visible range, switch to +/-30 dB before dragging up or down.
2. **Change the shape** — Right-click a point to select a filter type or disable that band.
3. **Reset gain** — Double-click a point with adjustable gain to return it to 0 dB.

> Shift-drag for precision. Direct shows the combined EQ at the selected frequency. In Settings, turn on Band detail for a close-up with its own scales.

<a id="topic-bands"></a>

### Select or bypass a band

The numbered row gives you access to all 24 bands, even when two points overlap.

1. **Pick a number** — The nearest point gets the drag. If points coincide, select the band by number first.
2. **Bypass just this band** — Click ON or OFF to compare its effect. Delete or Backspace disables the selected band when the editor has focus.

> A new number enables that band. Click again to toggle. Shift-click an active number for channel and Solo controls.

<a id="topic-freq"></a>

### Frequency

Frequency positions a band from 20 Hz to 20 kHz. Lower notes sit on the left of the graph.

1. **Set an exact value** — Double-click the frequency value, type a number and press Enter.
2. **Fine-tune by ear** — Hold Shift and drag a point horizontally for smaller changes.

> For 2.50 kHz, enter 2500, 2.5k or 2.5 kHz.

<a id="topic-gain"></a>

### Band gain

Gain boosts or cuts a Bell, shelf or Tilt. The other filters use different controls.

1. **Change the level** — Drag the knob vertically. Positive values boost a Bell, negative values cut it.
2. **Set the editing range** — Outside the +/-12 dB range, dragging a point only moves its frequency. Click +/-12 dB to switch to +/-30 dB and edit gain.
3. **Start over** — Double-click the point to reset the gain for that band.

> Double-click the number to type a value in dB.

<a id="topic-q"></a>

### Q and bandwidth

On a Bell, a higher Q affects a narrower range of frequencies. The centre stays in place.

1. **Select a Bell** — Choose a Bell with a small boost or cut so you can see the width.
2. **Adjust the width** — Drag Q or scroll over a point. Shading spans changes of at least 0.1 dB in the combined curve. It is not a fixed bandwidth.
3. **Listen in context** — Use a wider band for tone and a narrower band to target a ringing note.

> Scroll over the band point to adjust Q.

<a id="topic-channels"></a>

### Channel per band

Each band can process Stereo, Mid or Side. You can mix all three choices in a single EQ.

1. **Select the band** — Click a point or Shift-click an active band number. The numbered row helps when points overlap.
2. **Choose a channel** — Choose Mid or Side. M and S identify the points. Stereo has no letter. Use Undo to restore the previous choice.
3. **Read both curves** — The solid curve is the main channel in the legend. The dashed curve shows the other channel. A shared band affects both.
4. **Check a change** — During a drag, the dashed curve shows the starting response instead. The snapshot preview also replaces the comparison line.

> Channel choices follow snapshots and presets. Older sounds start in Stereo. Mono input ignores stored M/S choices.

<a id="topic-listen"></a>

### What Solo plays

Solo monitors the input before EQ and Saturation. Output still applies. The highlight is an approximate listening range.

1. **Bell, Notch and Band Pass** — Hear a band around the selected frequency. A higher Q narrows the area. You can hear a tone even if the EQ cuts it.
2. **Cuts and shelves** — Low Cut and Low Shelf monitor lows. High Cut and High Shelf monitor highs. This is a listening aid, not an exact subtraction.
3. **Tilt and stereo** — Tilt monitors the area around the pivot. Stereo keeps both speakers. Side can be silent if the input is mono.
4. **If Solo stops** — End Match or Changes first. Recording, switching sounds, closing the window or losing focus can end Solo.

> Use modest monitoring levels. A filter may remove a loud sound that you will hear again in Solo.

<a id="topic-detail"></a>

### Read a narrow band

The point is a band control. The EQ value describes the combined response, including nearby filters.

1. **Show a close-up** — In Settings enable Band detail, then select a point. Close the point controls to read the detail view.
2. **Check the scales** — Read the centre value and the local frequency and level scales. The full graph keeps its own range.
3. **Reveal high gain** — Switch to +/-30 dB if a point is outside the smaller range. Changing the view alone leaves your settings intact.

> At very high Q, a shelf can rise above the gain setting. Watch Output and listen for ringing.

<a id="topic-bell"></a>

### Bell

Boost or cut a range around one frequency. Q sets how wide the change is.

1. **Choose Bell** — Select an active band and click Bell.
2. **Find the centre** — Set Frequency to the note or region you want to change.
3. **Set the amount** — Adjust Gain, then fine-tune the width with Q.

> A Bell at 0 dB has no boost or cut. Adjust Gain first to see the width.

<a id="topic-cuts"></a>

### Low Cut & High Cut

Low Cut removes lows below a cutoff. High Cut removes highs above it. Slope replaces Gain and Q.

1. **Remove rumble** — Choose Low Cut, then raise Frequency until the rumble recedes. Stop before the sound loses body.
2. **Soften the top** — For the opposite effect, choose High Cut and lower Frequency.
3. **Set Slope** — With either cut selected, open Slope. Choose 6, 12, 18, 24, 36, 48, 72 or 96 dB/oct.

> Higher dB/oct values give a steeper roll-off. Older sounds retain their original filter behaviour.

<a id="topic-shelf"></a>

### Low & High Shelf

Lift or lower one end of the spectrum. The gain settles at a new level beyond the transition.

1. **Shape the bass** — Choose Low Shelf and set Frequency near the top of the range you want to change.
2. **Shape the treble** — For the top end instead, choose High Shelf and set the transition frequency.
3. **Adjust the shelf** — Start with a small change in Gain, then adjust Q.

> Use Q to shape the transition. Listen for a bump near the corner.

<a id="topic-notch"></a>

### Notch

Cut deeply at a specific frequency to remove a steady tone. Q controls the width.

1. **Choose Notch** — Select a band and click Notch. There is no Gain knob for this filter.
2. **Find the tone** — Type its frequency or move the point horizontally.
3. **Protect the music** — Increase Q to narrow the cut and check that nearby notes still sound natural.

> For a shallower cut, choose Bell and reduce Gain.

<a id="topic-bp"></a>

### Band Pass

Band Pass keeps a range around Frequency and attenuates lows and highs outside it.

1. **Isolate a range** — Click Band Pass and move Frequency to the region you want to keep.
2. **Set width and peak** — Adjust Q while watching Centre gain. Q of 1 gives 0 dB at the centre for this band alone.

> Centre gain is a readout. A higher Q can raise the centre level, so start at low volume.

<a id="topic-tilt"></a>

### Tilt

Tilt balances lows against highs around a pivot frequency.

1. **Choose a pivot** — Click Tilt and set Frequency to the centre of the tonal balance.
2. **Shift the balance** — Raise Gain for a brighter tone or lower it for a darker one.

> With +4 dB of Tilt, the low end moves down 2 dB and the high end up 2 dB.

## Snapshots & presets

<a id="topic-slots"></a>

### Snapshots A-Z

Keep up to 26 sounds, A to Z. Click a saved pair to recall it. In Manage pairs, Edit renames a pair and x removes the link. Both sounds stay.

1. **Duplicate the active sound** — Click + New snapshot or focus it and press Enter alone. The copy gets the first free letter. At 26, the button is disabled.
2. **Find a version** — In Snapshots, Tab or Shift+Tab to a row and press Enter to listen. Click its 1 or 2 button to assign a slot.
3. **Choose slot 1** — Click the left name to listen. Only its down arrow opens the list. Escape closes the list.
4. **Choose slot 2** — Click the right name to listen. In the down-arrow list, press 1 or 2, then a letter. Escape closes the list.
5. **Compare the pair** — Click the double arrow to switch sounds. Both letters keep their positions.
6. **Save a pair** — Click the star to link both snapshots. Saved pairs follow edits. Click the filled star to remove the link and its shortcut.
7. **Pin up to three pairs** — In Saved pairs, choose Pin. If all three places are full, choose a shortcut to replace. Drag a shortcut to Drop to move it. Unpin keeps the pair.

> Oversampling is shared. Save the song to keep snapshots, pairs and shortcuts.

<a id="topic-manage"></a>

### Lock, copy or remove

In Manage, select several names for a group action. Clear deselects them. Actions > Set color > None removes a colour tag.

1. **Organize snapshots** — Choose Manage. Click names to select without switching sounds. Arrows move a letter. Actions lets you set color, duplicate, lock or remove. Choose Done to listen again.
2. **Name or lock** — Open ... next to the snapshot name. Choose Rename... and press Enter, or choose Lock. Use Unlock to edit again.
3. **Protect the current sound** — In Snapshots, click Lock. To keep editing, click + New snapshot to make an unlocked copy.
4. **Copy to another letter** — Choose Copy to... and an unlocked destination. Review the saved pairs, then choose Replace or Cancel. The destination keeps its name.
5. **Remove or undo** — Open ... and choose Remove for the active unlocked letter. At least two remain. Confirm removal. Undo restores linked pairs and shortcuts too.

> Check host automation separately. Use the snapshot menu to save the current sound with Save as preset.

<a id="topic-load"></a>

### Load a preset

A preset is one sound from your library. Choose where to put it before you load it.

1. **Keep your original** — Click the preset name. Search by name or filter with SAT on. Use Up and Down to preview silently. Choose + New snapshot to keep your original.
2. **Compare EQ curves** — EQ difference shows preset minus snapshot in dB. Mid and Side have separate plots for M/S sounds. SAT and Output are separate.
3. **Prepare another slot** — Choose Load into... and an unlocked letter. Review the destination before replacing its sound. Escape closes the browser.

> An asterisk means the sound has changed. Renaming a snapshot leaves the preset file alone.

<a id="topic-save"></a>

### Save or delete a preset

Save preset writes the active sound to your library for use in other projects.

1. **Export one sound** — Select the letter you want. Click Save preset, type a valid file name and press Enter. Escape cancels.
2. **Check the name** — Confirm Overwrite only if you intend to replace an existing preset.
3. **Remove from the library** — Select a preset, click ... and confirm the move to Deleted. The file moves to Documents/SuzEQ/Presets/Deleted. Project copies stay in place.

> Use a new name to preserve an earlier preset. Flat is reserved.

<a id="topic-flat"></a>

### Reset one snapshot

Reset restores the letter shown on the button to Flat. Other snapshots and library files stay in place.

1. **Make room** — Click + New snapshot to duplicate your current sound.
2. **Reset the copy** — Check the letter on Reset, then click it. Unlock the slot first if necessary.

> For a fresh start that keeps the original, make a copy first.

## Saturation

<a id="topic-sat"></a>

### Add saturation

The upper Saturation button opens or closes the panel without changing the sound. The lower ON/OFF button switches the effect.

1. **Open the panel** — Click Saturation. The dashed wave is a -12 dBFS example. The solid wave includes Mix and Wet level. The number shows its positive peak before DC correction, not your audio.
2. **Enable processing** — Click OFF below Saturation. ON shows the position and mix. Pre means before EQ and Post means after EQ. Click ON to bypass the effect.
3. **Find the texture** — Raise Drive gradually. Listen to the edges of louder notes.
4. **Blend it in** — Reduce Mix until the effect sits behind the original sound.

> If you hear no change, check Saturation and Mix. At 0% Mix, ON and Dry mean EQ and oversampling can still be heard.

<a id="topic-drive"></a>

### Drive & Asymmetry

Drive changes how strongly peaks are rounded. Asymmetry makes the two halves of the waveform less symmetrical.

1. **Set the strength** — Turn on the switch and click Saturation. Adjust Drive from 0 to 24 dB. Check the effect on loud notes.
2. **Adjust Asymmetry** — Start at 0 for symmetrical shaping. Raise Asymmetry to round positive peaks more than negative ones.
3. **Balance the wet level** — Use Wet level to adjust the processed part before blending.

> More character can introduce even harmonics. Compare at a similar level.

<a id="topic-mix"></a>

### Mix & Wet level

Mix blends the signal entering Saturation with the saturated signal. Wet level trims only the saturated part.

1. **Listen to the wet signal** — Set Mix to 1.00 for the saturated path alone. Post 35% means saturation follows EQ and Mix is 0.35. Dry means Mix is zero.
2. **Set the wet level** — Adjust Wet level to balance the processed signal. Double-click its value to type a number and press Enter.
3. **Blend** — Lower Mix toward 0 for more of the dry signal. At 0, Wet level has no audible effect.

> Both paths share the oversampling filters. Output adjusts the whole signal after EQ and saturation.

<a id="topic-order"></a>

### Saturation order

The button in the saturation panel places SAT before or after EQ. This can change the tone.

1. **Before EQ** — Choose Before EQ. The EQ shapes the saturated sound. Input and Processed above the graph control only the display.
2. **After EQ** — Choose After EQ. EQ boosts can now push the saturation harder. Compare at a similar listening level.
3. **Check automation** — New sounds crossfade over 2 ms. Listen to fast changes. Older sounds can retain their original switching behaviour.

> Settings > Use exact SAT timing follows short order changes. Older projects start with it off.

## Analyzer & output

<a id="topic-analyzer"></a>

### Read the spectrum

The traces show energy across frequencies. The EQ curve shows filter response.

1. **See the input** — Enable Input above the graph to show the incoming spectrum.
2. **See the result** — Enable Processed to see the processed spectrum before the final Output control. Both traces can be visible.
3. **Pause the display** — Click Freeze to stop the spectrum moving. Click again to resume. Check these switches if the display looks empty.

> Freeze holds the picture while audio keeps playing.

<a id="topic-changes"></a>

### Changes

Changes compares the input with the final output, including Output gain. It measures only on request.

1. **Measure a phrase** — Choose Changes. Play a phrase and click Measure 3 s. Keep settings steady. Closing the panel cancels the measurement.
2. **Read the result** — Compare the share of energy in six frequency ranges. Open Details for RMS levels and sample peaks in dBFS.
3. **Compare by ear** — For a listening comparison before Output gain, use Match level. It opens a separate panel.

> A larger share can result from cuts elsewhere. A dash means too little data. No audio is saved.

<a id="topic-match"></a>

### Match level

Compare input and processed audio before Output gain. Preview lowers the louder side temporarily. Output still applies to both.

1. **Open Match level** — Click Match level above the graph. In small windows the button reads Match. Opening it closes Changes.
2. **Measure the same phrase** — Play a representative phrase. Click Measure 3 s and keep settings steady. After edits, choose Measure again.
3. **Listen at matched levels** — Replay the phrase and choose Preview match. The measured difference stays fixed. Your Output setting stays unchanged.
4. **Switch between signals** — Use Hear input and Hear processed to compare tone. The preview does not limit peaks.
5. **Return to the mix** — Choose Stop preview before recording or rendering in real time. Closing the panel also restores normal playback.

> Stop preview before recording or rendering in real time. Closing the panel also ends preview.

<a id="topic-os"></a>

### Oversampling

Oversampling runs EQ and saturation at a higher rate. It can reduce aliasing, especially with high Drive.

1. **Choose a factor** — Stop first, then click the multiplier. Choose 1x for direct processing or 2x to 16x to reduce aliasing. Higher factors use more CPU.
2. **Track with Low Latency** — Low Latency uses the original filter. A separate dry track can cancel some treble even with host delay compensation.
3. **Mix with Linear Phase** — Linear Phase aligns the oversampling filters. EQ bands still shift phase. Check sharp attacks for a faint pre-ring.
4. **Check the delay** — At 1x both filters are inactive. During playback, recording or export, changes are blocked and never queued. Press Escape to close.
5. **Save with the song** — All snapshots in this instance share the factor and filter. Older songs use Low Latency. Export uses the same settings as playback.
6. **Try 1x and 2x** — Start at 1x. With strong saturation, measure and preview with Match level. Stop preview and playback. Try 2x, measure again and compare treble at equal loudness.
7. **Return to 1x** — Stop preview before recording or real-time export. Stop playback, open Oversampling and choose 1x. The filter is now inactive.
8. **Blend saturation internally** — Use Mix in the Saturation panel to blend dry and saturated sound through the same oversampling filters.

> For a separate dry track, try Linear Phase with host delay compensation. Stop playback or recording to change the factor or filter.

<a id="topic-out"></a>

### Output level

Output changes the final level of the entire signal. It follows EQ and saturation.

1. **Output protection** — Above +24 dBFS or on numerical overload, both channels mute. Open Details to see why. Choose Move if the notice covers a band.
2. **Restore audio** — Lower the level and play a signal at or below 0 dBFS. When ready, choose Resume for a short fade-in.
3. **Check export** — If Check export appears, inspect the file. Dismiss only closes the message. Fix the cause, export again and listen to the result.

> OUT > 0 dB warns about sample peaks. Check the next device and your final output.

## Workflow

<a id="topic-keys"></a>

### Shortcuts & undo

Use these shortcuts when the plug-in has keyboard focus. A host may intercept keys.

1. **Edit a point** — Shift-drag for precision. Scroll on a Bell point to change Q. Right-click for filter types.
2. **Disable a band** — Press Delete or Backspace for the selected band, or click ON.
3. **Undo and redo** — Use Ctrl+Z to undo and Ctrl+Y or Ctrl+Shift+Z to redo. Open the arrow for up to 100 edits in this instance. Reloading clears history. Files stay unchanged.

> In menus, use arrows or Tab to move, Enter to choose and Escape to close. When editing a name, Enter confirms and Escape cancels.

<a id="topic-host"></a>

### Automation & recall

Automation lets your host replay a knob movement over time. Save a test copy before experimenting.

1. **Pick a control** — Select an unlocked Bell band. In your host, assign an automation lane to its Gain.
2. **Draw a move** — Draw a small ramp and start playback before the ramp. Watch Gain follow it.
3. **Check recall** — Save a copy, reopen it and check the first beat and your snapshot list. Verify host automation before relying on it.

> An older project can keep its original filter and saturation response. Save under a new name when testing a new build.

<a id="topic-skin"></a>

### Skins & window size

Click the SuzEQ name, skin name or arrow to change the look of this instance. Your audio settings stay the same.

1. **Choose a skin** — Pick Classic, Tape, Skiffer, Walnut, Folio or Pulse.
2. **Settings** — Open the gear for Band detail, Hover tips, window size and the User Guide. Audio warnings stay active.
3. **UI zoom** — Click the percentage to scale the whole window. Dimmed sizes exceed the screen. Choose Fit to screen on a smaller display.
4. **Window size** — Drag the lower-right corner for more graph space at the same text size. If the host declines a resize, try a smaller window.

> Fit to screen reduces graph space first. Reopen the percentage menu and choose Restore previous view when available. Reset view restores the starting size.

<a id="topic-historyGuide"></a>

### Edit history

Use the arrow beside Redo to see earlier and later edits for this instance. Closing the editor keeps them.

1. **Check the next step** — Point to Undo or Redo to see what it changes. Ctrl+Z goes back. Ctrl+Y or Ctrl+Shift+Z goes forward.
2. **Jump to an edit** — Open the list and choose a step. Use arrows and Enter or click. Escape closes without jumping.
3. **Start a new direction** — Editing after Undo replaces the later steps. Up to 100 edits are kept. Reloading the project starts fresh.

> History does not undo preset file changes, oversampling settings or playback automation.

<a id="topic-recover"></a>

### Recovered projects

If a saved list cannot be read in full, SuzEQ may open a protected copy. Read the message before editing.

1. **Check what returned** — Open Snapshots. Some pairs or shortcuts may be missing. If only one sound returned, A and B contain that same sound.
2. **Keep protected** — Choose Keep protected if unsure. Save a separate copy of the song in the host before allowing changes.
3. **Allow edits** — Only choose Allow edits on a copy. Saving it can replace the original list. Check the snapshots again after reopening.

> Keep an untouched copy of the original project. An older version may ignore Mid and Side settings.

<a id="topic-guide"></a>

### Choose your help

Use as much or as little help as you like. You can mix without opening the guide.

1. **Short hints** — Toggle Hover tips in Settings to show or hide hints at the pointer or keyboard focus. Audio warnings stay active.
2. **Quick Help** — Click ? and point to a control. Click to pin its card. Unpin resumes hints. Use Left and Right to explore and Escape to leave.
3. **User Guide** — Open User Guide from Settings or Quick Help. Search, use Up or Down to select a topic, then click Show me. Use Left or Right to step through it.

> Show me is a silent walkthrough. Close help to try the controls. Your sound stays unchanged during the tour.

<a id="topic-files"></a>

### What gets saved

A project stores the snapshot bank. A preset carries a single sound. Save both if you need both.

1. **Save a reusable sound** — Save preset includes the band channels, filters, SAT and Output. Check the name before overwriting a file.
2. **Keep comparisons** — Save the song in your host to retain the snapshot bank, its order, locks, saved pairs and pinned shortcuts.
3. **Check shared settings** — Oversampling applies to this instance across snapshots. Stop the host to change factor or filter. Solo and Undo history are temporary.

> A preset name and a snapshot name are independent. Changing a file does not update copies already in a project.

<a id="topic-about"></a>

### About SuzEQ

SuzEQ is a 24-band parametric EQ by Wiseman.

1. **Read the terms** — Click the symbol or About at the top left, or choose Settings > About SuzEQ. Read AGPLv3 and Third-party notices work offline. Back returns to About.
2. **Learn by example** — In User Guide, search or Tab to a topic and press Enter. Show me highlights controls without changing your sound.

> Click About at the top left. Discord Channel opens the invite in your browser. Both licence documents work offline.

<img src="../assets/VST.png" alt="VST® Compatible" width="92">

VST is a registered trademark of Steinberg Media Technologies GmbH.
