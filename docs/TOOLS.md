# 210 editing tools and details

[Open the workflow guide](STUDIO.md) · [Back to the editor](../README.md)

Each number describes an editing action or something the editor does for you. A set of similar presets counts once. The linked tests cover the workflows in each section. Some details also need hands-on checks with your material, your audio device or a connected provider.

## Tracks and timeline

Related checks in [TrackDeskWindow](../tests/TrackDeskWindow.cpp), [EditTests](../tests/EditTests.cpp), [RevisionTests](../tests/RevisionTests.cpp), [CompositionTests](../tests/CompositionTests.cpp), [EditorGraphTests](../tests/EditorGraphTests.cpp).

1. Add an empty video layer with **+ Video**.
2. Add an empty sound lane with **+ Audio**.
3. Keep deliberately empty tracks across clip removal, save, reopen and duplicate cut.
4. Stack up to 16 video tracks, with the same compositing order in preview and export.
5. Mix up to 32 audio tracks, including independent pan, solo and levels at the highest track number.
6. Name a track and read its label in the mixer and at normal timeline heights.
7. Assign a color to distinguish a track and its clips.
8. Select all linked clips that use a particular track.
9. Reorder a track with its clips and settings while keeping the other media type in place.
10. Remove an empty track between other tracks without losing clips or shifting a locked track.
11. Move just the selected picture or sound to a different track from its header.
12. Route picture and sound to separate destinations when placing a source from the bin.
13. Place picture alone, leaving the source’s audio out of a cutaway.
14. Bring the newly created track into view in a crowded timeline.
15. Clear locks, solos or mutes across a media type as one undoable action.
16. Keep the first source’s frame rate after arranging empty tracks.
17. Keep the original output dimensions when reordering mixed-size video layers.
18. Switch a synchronized interview angle without overwriting an unrelated cutaway.

## Advanced trimming, rhythm and cues

Related checks in [PrecisionTrimTests](../tests/PrecisionTrimTests.cpp), [RhythmCutTests](../tests/RhythmCutTests.cpp), [RhythmTests](../tests/RhythmTests.cpp), [FineEditWindow](../tests/FineEditWindow.cpp).

19. Slip a clip’s source frames under its existing timeline position.
20. Slide a clip between two neighbors while keeping its own source frames.
21. Roll an incoming or outgoing cut without changing total running time.
22. Inspect four source frames around a proposed trim before applying it.
23. Keep the trim slider responsive while the latest source pictures decode in the background.
24. See how far an edit can move without exhausting handles or breaking a transition.
25. Name and color markers, including one at frame zero. Click a cue name on the ruler to seek.
26. Find a cue by words, frame number or timecode.
27. Move a marker to a precise frame without replacing a different cue.
28. Carry cue names through a transcript cut that removes time.
29. Detect a steady pulse from the audible mix on the device.
30. Find individual accents even when the detector cannot establish a steady beat.
31. Tap a tempo or enter a fractional BPM for a manual grid.
32. Choose an interval and an offset to work on alternate beats or syncopations.
33. Inspect proposed hits on a clickable time strip.
34. Add an entire beat grid to the existing markers as one undoable change.
35. Split the selected clip at hits within a range while keeping linked audio together.
36. Make a separate picture montage from an ordered selection of bin files, preserving the soundtrack.
37. Advance the source position on repeated uses of a file before cycling back.

## Motion Studio

Related checks in [MotionRecipeTests](../tests/MotionRecipeTests.cpp), [MotionArtTests](../tests/MotionArtTests.cpp), [MotionDeskWindow](../tests/MotionDeskWindow.cpp), [QueueTransitions](../tests/QueueTransitions.cpp).

38. Render a complete silent H.264 take on the device, without a video-model subscription.
39. Direct a sequence of up to six scenes from a local text sketch.
40. Use the six procedural environments as starting points for an original composition.
41. Extract display titles and secondary copy from quoted words.
42. Adjust the camera’s direction, easing, hold or return independently per beat.
43. Vary the scene’s motion intensity separately from its duration.
44. Set the light and sky colors by hexadecimal value or a paired palette.
45. Repeat a composition from a seed or try another variation.
46. Reorder, add, copy and remove individual beats.
47. Divide a take by relative time shares, keeping every beat on whole frames.
48. Choose a cut, dissolve, wipe or dip through black for each join.
49. Place an approved reference picture on a specific beat.
50. Refresh changed pictures without discarding hand-edited scene settings.
51. Scrub the rendered preview while obsolete requests are skipped.
52. Ask Codex or Claude Code to propose a structured motion design after reviewing the text.
53. Let the other writer refine the current design in a second reviewed request.
54. Switch between a new proposal and the preceding beat list.
55. Inspect, copy, validate and apply a JSON recipe without executing code from the writer.
56. Keep recent motion drafts with the project and reopen them after a restart.
57. Recover a design from a previous generation request or a superseded shot version.
58. Save an exact rendered frame as an approved reference and create a new shot for a video model.
59. Load the editable wide First Light or portrait Night Shift study without changing the project shape.
60. Preserve the changed draft before switching to a previous version.
61. Edit a motion recipe even when a reference is offline, then reconnect the image and refresh.
62. Run a local scene render while a video model is occupied.
63. Insert a take as named clips and cues that follow trims and speed changes in the target cut.
64. Prepare a group of video shots from reviewed beat midpoints, each with its own approved picture.
65. Leave text out of video-model reference images while keeping it in the original recipe.

## Story and shot planning

Related checks in [StoryDeskWindow](../tests/StoryDeskWindow.cpp), [ModelDeskWindow](../tests/ModelDeskWindow.cpp).

66. Select a story passage from a proportional map of its beats.
67. Navigate by beat and see the corresponding heading.
68. Move a story beat with its heading while retaining the previous order in history.
69. Check a tentative runtime against the story’s length and apply the suggested fit.
70. Read a live shot count and budget estimate for that runtime.
71. Review pacing and approximate read-aloud time for each passage.
72. Jump to structural and wording issues such as a rushed ending or nearly identical openings.
73. See the selected word count and a warning near the story size limit.
74. Compare up to three shortlisted video models side by side.
75. Filter connected models by shot length, picture requirements and frame shape.
76. See why a model does not fit and the nearest supported duration.
77. Simulate a different duration, take count or sound choice without changing the shot.
78. See the calculation behind an estimate and how many takes fit the remaining budget.
79. Narrow the model list by remaining budget or picture support.
80. Sort suitable options by estimated cost or Elo.
81. Return directly to the previously selected model.
82. Evaluate unsaved directions and timing in the New shot sheet.
83. Choose a specific approved angle from a menu or keep just the first permitted pictures.
84. Spot conflicting camera directions and overlong prompts while writing.
85. Undo a prompt-helper edit or an accepted refinement.

## Ask Aureon

Related checks in [EditRequestTests](../tests/EditRequestTests.cpp), [AssistantTests](../tests/AssistantTests.cpp), [EditingWindow](../tests/EditingWindow.cpp), [SpeechTests](../tests/SpeechTests.cpp).

86. Copy a grade from one numbered clip to another.
87. Copy sound settings by request.
88. Cap the length of the clips in a cut.
89. Remove shots shorter than a chosen threshold.
90. Fit a clip to an exact duration from Ask or the Inspector, with the speed and final trim shown for review.
91. Insert a timed stretch of black before a specific clip.
92. Keep just a specified time range.
93. Swap two clips.
94. Make several duplicates in one reviewed operation.
95. Layer one clip over another on an available track.
96. Use alternating punch-ins to soften jump cuts.
97. Mark the picture cuts.
98. Clear selected markers or all markers.
99. Split clips at existing markers.
100. Locate and mark a spoken phrase.
101. Mute a matching phrase without muting the rest of its clip.
102. Remove repeated spoken words.
103. Apply dialogue clarity settings.
104. Restyle captions through a reviewed instruction.
105. End the sound with its picture.
106. Reject unsupported extra clauses instead of silently dropping part of a request.
107. Resolve a follow-up “it” against the clip named earlier in the same instruction.

## Project bin

Related checks in [SmartBinWindow](../tests/SmartBinWindow.cpp).

108. Filter by used, unused, media type, storage kind or file health.
109. Combine filter groups with live counts and removable filter chips.
110. Search specific fields, phrases, exclusions and duration bounds in one query.
111. Sort numbered filenames naturally and reverse any sort.
112. Sort sources by duration, use count or bin.
113. Switch between a thumbnail view and a compact list.
114. Jump to successive uses of the same source in the timeline.
115. Select every use of one source, including separately linked audio.
116. Multi-select a range of files and act on just the visible selection.
117. Append the selected footage in display order with one Undo.
118. Move several files to a bin and add or remove tags together.
119. Refresh missing-file warnings when returning to the editor and open repair at the affected file.

## Viewer

Related checks in [MonitorWindow](../tests/MonitorWindow.cpp).

120. Hold a frame while moving through the cut.
121. Drag a wipe boundary between a held picture and the live one.
122. Compare images side by side or as an adjustable blend.
123. Enter an absolute or relative position using timecode, frames or seconds.
124. Switch display units and check time remaining.
125. Zoom up to 8× at the pointer and pan across the picture.
126. Check action and title safety, center, thirds and diagonal guides.
127. Preview a different crop with the lost area dimmed.
128. Loop a marked range or the whole cut.
129. Read cuts, markers, the held frame and range on the monitor scrub bar.
130. Mirror the preview and switch the surrounding tone for a fresh look.
131. Identify the clip at the current frame while respecting hidden tracks.

## Color

Related checks in [ColorLabWindow](../tests/ColorLabWindow.cpp).

132. Save and reuse named looks across projects.
133. Restore a recently removed look.
134. Start from a curated film, monochrome or creative grade.
135. Scale a whole look from zero to twice its original strength.
136. See the untreated source without adding a timeline edit.
137. Keep separate A and B versions of a clip’s grade during a session.
138. Type precise values or switch every slider to finer steps.
139. Reset one control and see how many adjustments are active in each section.
140. Correct exposure and color balance separately from the current frame.
141. Hold a shot’s color measurements and match another shot to it.
142. Inspect brightness across the picture with a waveform.
143. Compare channel balance with an RGB parade.
144. Inspect hue and saturation on a vectorscope with a skin-tone reference.
145. Read clipping percentages and a verbal description of the color cast.

## Sound

Related checks in [MixDeskWindow](../tests/MixDeskWindow.cpp), [FineEditWindow](../tests/FineEditWindow.cpp).

146. Enter clip and track levels in decibels or percentages.
147. Nudge a level by one dB without losing keyboard focus.
148. Type a pan location such as L30, R25 or C.
149. See why a track is silent and how many active tracks are heard.
150. Jump from a channel strip to the clip at or near the playhead.
151. Read peak hold, the highest level and an overload count.
152. Type an automation point’s exact level.
153. Move a volume point by one frame without replacing another key.
154. Raise or lower all keys or just the section around the playhead.
155. Create a one-second dip or silence around the playhead.
156. See the EQ response curve, fine-tune in half-dB steps and revert unapplied settings.
157. Paste a saved sound treatment in one step, preserving the receiving clip’s automation.
158. Play or loop the selected sound clip.
159. Avoid applying the clip gain twice when creating the first automation key.

## Transcript and subtitles

Related checks in [DialogueTests](../tests/DialogueTests.cpp), [SpeechTests](../tests/SpeechTests.cpp), [PlaybackTests](../tests/PlaybackTests.cpp), [WordsWindow](../tests/WordsWindow.cpp).

160. Find words and phrases across differences in case, accents and punctuation.
161. Step through matches with the playhead following.
162. Review individual replacements and select which ones to apply.
163. Rewrite a phrase while keeping the timing of unchanged words.
164. Undo and redo transcript edits independently of timeline edits.
165. Undo even the first subtitle import and restore the source’s untranscribed state.
166. Review fillers and repeated words individually before cutting.
167. Keep only the selected passage.
168. Play only the words you select.
169. Copy a selected passage to the clipboard.
170. Double-click a sentence and navigate between lines with the arrow keys.
171. Check captions for excessive speed, insufficient reading time and line width.
172. Balance long exported subtitles across two lines.
173. Save a timestamped text transcript.
174. Preserve literal ampersands and angle brackets through SRT and WebVTT round trips.

## Graphics

Related checks in [GraphicWorkflow](../tests/GraphicWorkflow.cpp), [GraphicsWindow](../tests/GraphicsWindow.cpp).

175. Align a layer or a whole graphic to the title-safe frame.
176. Align one layer to another.
177. Enter exact position, size and turn with keyboard stepping.
178. Reflect a layout while keeping words readable.
179. Name layers and move them to the front or back.
180. Copy a layer’s look or its movement separately.
181. Mask a layer inside another or add a plate behind text.
182. Turn text into an animated numeric counter.
183. Apply motion presets to an individual layer or to the whole design.
184. Stagger layer arrivals or synchronize them.
185. Retime an animation and its keys together.
186. Jump through graphic keyframes and change the easing for a group.
187. Fit a graphic to a clip, to the full cut or to the playhead.
188. Search templates by purpose and retain favorites and recently used templates.

## Film Check

Related checks in [FilmCheckTests](../tests/FilmCheckTests.cpp), [FineEditWindow](../tests/FineEditWindow.cpp), [FixShotWindow](../tests/FixShotWindow.cpp).

189. Identify frames accidentally repeated at a cut.
190. Find brief holes in an upper layer that expose the shot underneath.
191. Flag picture and audio that have slipped out of sync.
192. Find ineffective dissolves and solos that hide other clips.
193. Check titles that run beyond the film or disappear too fast to read.
194. Detect a continuation that repeats the tail of its source.
195. Flag accidental freezes and black frames inside a source.
196. Check for an abrupt change of brightness or color in a generated continuation.
197. Find shots made from inconsistent versions of an approved reference.
198. Flag clicks, sudden endings and short gaps in sound.
199. Find large level changes between neighboring clips.
200. Check for one-sided audio and stereo cancellation in mono.
201. Flag unintended bars, an exposed edge during motion and heavy enlargement.
202. Identify mixed frame rates and incomplete transcription when captions are enabled.
203. Apply an offered repair as the exact reviewed edit and automatically recheck the cut.

## Editorial handoff

Related checks in [HandoffTests](../tests/HandoffTests.cpp), [TrackDeskWindow](../tests/TrackDeskWindow.cpp).

204. Export a multitrack OpenTimelineIO timeline with source references and named cues.
205. Export a CMX3600 main-picture EDL with limits checked before writing.
206. Write a spreadsheet of picture and sound events with time ranges and settings.
207. Write a media inventory for relinking source files.
208. Export a cue sheet with marker names, colors and picture context.
209. Generate chapter text from eligible marker times and names.
210. Save a printable offline review page with a track map and space for notes.
