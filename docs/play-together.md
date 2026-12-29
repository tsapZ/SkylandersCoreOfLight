# Play together (beta)

Online co-op for the six games. The game runs on one PC, the host's. Everyone else sees and hears it and plays along
with their own controller or keyboard, and with their own Skylanders if they like. Only the host needs the game.

This is a beta: I tested it on my own PCs, not yet on many different connections. If something doesn't work, a report
helps a lot (see below).

## What you need

- Everyone: Core of Light 0.8.0-beta.1 or newer on **Windows**, and a controller for each player. From 0.9.0-beta.4 on a friend can also
  join from **Linux** (very new, so far only tried on one PC of mine; it uses the FFmpeg of your system, the package is
  called `ffmpeg` almost everywhere). The host needs Windows. From 0.8.0-beta.3 on the
  friend who joins can also play with the keyboard.
- The host: the game set up, in its newest version, and about 6 Mbit/s of upload for each friend.
- A way to send each other a text, Discord for example. There is no server of mine in between and no account.

All six games take two players. Spyro's Adventure takes up to four (three friends) once its third and fourth
player are turned on in the game's settings, page *Extras*.

## Start a session

1. **Host:** *Play together* on the start screen (press the left stick, or C), *Host a game*, and choose the game.
2. **Host:** invite a friend. The launcher makes a code and copies it. Send it to your friend.
3. **Friend:** *Play together*, *Join a friend*, and paste the code. The launcher copies a reply. Send that back.
4. **Host:** paste the reply. The launcher checks the connection and shows the ping.
5. The game starts, and the friend's window opens by itself.

A code works once, for one friend. Only give it to people you know: the two PCs connect directly, so each side can see
the other's IP address, as in any game without a server.

## Your own Skylanders

As a guest you can bring your own figures. They appear on the host's portal, and what they earn is saved into your
file on your PC. Before the first change a copy of the figure is kept next to it. If you don't want them changed,
choose that before you join.

## Keyboard

The friend who joins has the games' usual keys while the game's window is in front: WASD to walk, Space is A,
Backspace B, L X, P Y, Q and E the triggers, 1 and 3 the shoulder buttons, the arrow keys the right stick (with Shift
the D-pad), Tab is Back and Enter Start. The host's keyboard works as long as *F4 > Controls > Keyboard and mouse* is
on, which it is by default.

## Picture quality

X on the Host / Join screen steps through *automatic*, 10, 15, 25 and 40 Mbit/s for each friend. Automatic means
6 Mbit/s over the internet and up to 20 in the same home network. If the line can't carry that, the picture goes down
by itself. More looks better in fast scenes, but needs that much upload.

## If it doesn't work

- **No connection:** update Core of Light on both PCs first and make new codes. The launcher says above the seats what is
  in the way and what the two of you can do. Two strict routers (often with mobile internet, some providers, company or
  school networks) allow no direct connection: turn on UPnP in one of them, or both join the same free VPN and make new
  codes. Radmin VPN worked for one player.
- **The friend's controller does nothing:** before 0.8.0-beta.2 only Xbox-style controllers worked for a friend. Now
  PlayStation and Switch controllers work too, without DS4Windows. With several connected, the one you press a button
  on counts. The launcher says *No controller found* when it sees none.
- **The video encoder is busy:** the host's graphics card sends the picture. A recording program (OBS for example) can
  take its encoder; close it and invite again.
- **Choppy picture:** choose a lower picture quality, and use a cable instead of Wi-Fi if you can.
- **Report it:** *Report a problem* in the launcher, on one of the two PCs: it holds the numbers of both sides. The report says how the connection ran
  (ping, picture, losses, why it ended). That part has no names, IP addresses, codes or figure names in it.
  Send it in an [issue](https://github.com/tsapZ/SkylandersCoreOfLight/issues) or on Discord, whichever you prefer.
