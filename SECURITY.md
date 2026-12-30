# Security

## Report a vulnerability

Please **do not write the details in a public issue**.

1. Open the page [Security](https://github.com/mazhar266/mazedorado/security) of this repository and choose **Report a vulnerability**. Only the maintainer can read the report.
2. If there is no such button, open an [issue](https://github.com/mazhar266/mazedorado/issues) that says only that you want to report a security problem. You will get a private way to send the details.

Helpful in a report:

- the version of Mazedorado, your system and, for 3D, your graphics card and its driver; the first lines of `log.txt` have most of it
- what happens, and what an attacker could do with it
- the smallest project, file or script that shows the problem

This is a small project, so there is no guaranteed time for an answer or a fix. Please give us the chance to publish a fix before you publish the details. If you want, the release notes name you.

## Supported versions

| Version | Security fixes |
|---|---|
| 3 (branch `main`) | Yes |
| 2 | Please move to version 3, which runs the projects of version 2 unchanged |
| 1 | No |

## Run only games you trust

A game for Mazedorado is a program: its Lua scripts run on your computer. The engine limits what they can do:

- Scripts have no functions for files, for other programs or for the network, and cannot load compiled Lua code.
- Assets are loaded only from the folder of the game. Saved games are written only to the game's own folder among the user's data.
- A script that runs for too long is stopped.

**These limits catch mistakes. They are not a protection against hostile games.** A script can use up all memory, for example, and a slow library function cannot be interrupted. So treat a game from a stranger like any other program from a stranger. The same is true for opening it in the editor.

## What counts as a vulnerability

Please report privately:

- a script that reads or writes files outside of the places named above, starts a program, or runs its own machine code
- a picture, model, sound, font, map, scene or saved game that makes the player or the editor write outside of its memory or run foreign code
- a security problem in a library that Mazedorado contains, if it can be reached through the engine
- a problem in the build or in the published packages that lets somebody change what users download

These are ordinary errors, and a public issue is the right place:

- a script that uses too much memory or time, or makes its own game stop
- a crash without a sign that foreign code could run
- cheating in a game, such as changed saved games

## Packages

Download packages only from the page [Releases](https://github.com/mazhar266/mazedorado/releases) of this repository. The programs are not signed yet, so Windows and macOS may warn before the first start. GitHub shows the SHA-256 of every file there; compare it if you got the file from somewhere else.

The libraries in the engine have fixed versions, and the build checks the SHA-256 of each download.
