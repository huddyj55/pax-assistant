# Natural voice (runs on the phone)

The Pax Assistant page makes Pax's natural voice right on your phone with **Piper** text-to-speech,
then sends the sound to the speaker.

- `tts.js`: [@mintplex-labs/piper-tts-web](https://www.npmjs.com/package/@mintplex-labs/piper-tts-web) 1.0.5 bundled with onnxruntime-web 1.18.0 (MIT).
- `ort-wasm*.wasm`: [onnxruntime-web](https://www.npmjs.com/package/onnxruntime-web) 1.18.0 (MIT).
- `piper_phonemize.*`: [@diffusionstudio/piper-wasm](https://www.npmjs.com/package/@diffusionstudio/piper-wasm) 1.0.0 (espeak-ng data, GPL-3.0).
- The voices themselves ([Piper voices](https://huggingface.co/rhasspy/piper-voices), MIT/CC licenses per voice)
  download from Hugging Face the first time (about 60 MB) and are saved on the phone.
