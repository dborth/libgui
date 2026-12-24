# Audio

`AudioDriver` provides fixed one-shot PCM voices and exactly one streamed OGG
track at a time. `GuiSound` wraps both: a looping sound is treated as music
and takes the single stream, and a non-looping sound is a sound effect on a
voice. `GuiSound::setDefaultVolume(VOLUME_TYPE::MUSIC, ...)` and
`VOLUME_TYPE::SFX` set independent global volumes (0-100) for the two
categories; changing the music volume takes effect immediately on the track
that is playing. OGG decoding is done by the platform-independent
`GuiSoundOggPlayer` (Tremor) on a background thread, on every platform. On
Wii U, sound is mixed to both the TV and the GamePad. On Switch, audren plays
the 16 voices and the stream through the console's own output, with a thread
refilling the stream once per renderer frame and holding every voice and the
stream while the app is out of the foreground (the app is not suspended there,
so audren would otherwise keep playing behind the HOME menu); the one-shot PCM assets are
big-endian, as the Wii and Wii U play them natively, and are byte-swapped as
they are copied into the audio memory pool. On Linux, `SdlAudioDriver` is a
software mixer on SDL's audio callback with the same 16 voices and one stream,
byte-swapping the one-shot assets in the same way; with no audio device it is
inert instead of failing.


[Back to the README](../README.md)
