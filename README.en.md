# BlueSalamanca

[Español](README.md) · **English**

Your ChatGPT Dot sees and hears the window you choose. You talk to it in a small chat that stays on top, and it answers in a bubble without making you switch programs. One single window for Windows.

Created by **Sax**. Free for noncommercial use. The interface is in Spanish and English, with night and day modes.

![BlueSalamanca panel](docs/panel.png)

## What it does

| Part | Purpose |
|---|---|
| **Chat** | Shrinks the ChatGPT app (480 × 600) and keeps it on top. Read, type and call from there |
| **Share window** | Pick one window. Your Dot gets its image and its sound, with speech turned into text |
| **Bubble** | Shows the answer over whatever you are doing. Font size, color and transparency are adjustable |
| **Video sheets** | Turns a clip into numbered, timestamped sheets you can send to your Dot |
| **Click-through** | You still see the chat or bubble, but clicks go to what is behind it |

## Requirements

- 64-bit Windows 10 or 11
- [Python](https://www.python.org/downloads/) 3.12, 3.13 or 3.14
- .NET 10 Runtime, for sound: `winget install Microsoft.DotNet.Runtime.10`
- The ChatGPT app for Windows, with a Dot that can read files on your PC
- 1.4 GB of free space. About 820 MB are downloaded once

## Install

1. Download the project (**Code → Download ZIP**) and extract it.
2. Open `Instalar.cmd`. It needs no administrator rights and installs no services.
3. Open `BlueSalamanca.cmd`.

The first time, press **First time: copy instructions**, paste them into your Dot's chat and send them. They tell it where to read what you share. Repeat this if you move the folder.

The **—** button sends the window to an icon next to the clock, sometimes behind the arrow. Click it to bring the window back, or right-click for the menu. Sharing keeps running.

The top of **Settings** has the day/night mode and the language. The first time it follows the Windows language and night mode; after that it remembers your choice. If you change the language, copy the instructions again so your Dot answers in it.

## Privacy

- It captures only the window you pick. It never listens to ChatGPT.
- Image and speech are processed on your PC. They reach ChatGPT when your Dot reads the files to answer you.
- Stopping or closing deletes what was seen and heard. Video sheets stay until you delete them.
- It does not read or write your chat, and uses no keys or paid APIs.

## Limits

- The chat cannot go below 480 × 600; the ChatGPT app sets that.
- It is not visible over exclusive full-screen games.
- Minimizing the shared window stops sharing.
- Speech recognition is set up for Spanish and may be less accurate in other languages.
- The programs are unsigned, so Windows may show a warning.

[`laboratorio`](laboratorio/README.md) holds where it came from: Puntero Verde, the first C++ prototype and the latency studies.

## License

[PolyForm Noncommercial 1.0.0](LICENSE). Use, change and share it for free, with two conditions:

- **Credit Sax**: keep the `Required Notice` line of the license in every copy or version.
- **No commercial use.** That needs separate permission.

Third-party parts are listed in [AVISOS.md](AVISOS.md). This is an unofficial project, not affiliated with OpenAI.
