// What of the co-op add-on's lines reaches the launcher's log (coop_report.h): the numbers, and nothing about who
// played. All names, addresses and codes here are made up.

#include <cstdio>
#include <string>

#include "coop_report.h"

using coreoflight::CoopReportLine;

static int failed = 0;

static void Is(const char* line, const char* want) {
  const std::string got = CoopReportLine(line);
  if (got == want) return;
  std::printf("FAIL \"%s\"\n  got  \"%s\"\n  want \"%s\"\n", line, got.c_str(), want);
  ++failed;
}

int main() {
  // What a report needs.
  Is("CHECK rtt=23 shown=118/120 latency=41 kbps=5800 -> ok", "CHECK rtt=23 shown=118/120 latency=41 kbps=5800 ok");
  Is("CHECK rtt=210 shown=3/120 latency=400 kbps=900 -> slow",
     "CHECK rtt=210 shown=3/120 latency=400 kbps=900 slow");
  Is("RTT n=601 got=601 median=0.19 p95=0.23 max=0.40", "RTT n=601 got=601 median=0.19 p95=0.23 max=0.40");
  Is("RATE cut t=12.5 target=3000 from=6000 queue=80.1 frame_loss=0.020 packet_loss=0.010 arrived_kbps=2900 cut",
     "RATE t=12.5 target=3000 from=6000 queue=80.1 frame_loss=0.020 packet_loss=0.010 arrived_kbps=2900");
  Is("RATECTL changes=8 min=5000 mean=7174 last=5130 (--no-rate-control turns it off)",
     "RATECTL changes=8 min=5000 mean=7174 last=5130");
  Is("PICTURE 1920x1080 in 1920x1088", "PICTURE 1920x1080");
  Is("ENCODER AMDh265Encoder (hardware)", "ENCODER AMD hardware");
  Is("ENCODER Microsoft H.264 encoder (software); hardware: activating the hardware encoder (0x80004005)",
     "ENCODER Microsoft (card encoder: would not start)");
  Is("ENCODER Microsoft H.264 encoder (software); hardware: no hardware H.264 encoder",
     "ENCODER Microsoft (card encoder: none)");
  Is("ERROR --capture needs the hardware encoder", "ERROR --capture needs the hardware encoder");
  Is("DECODER FFmpeg H.264 VA-API (hardware)", "DECODER FFmpeg hardware");
  Is("DECODER FFmpeg H.264 (software) (the card refused: VA-API: Input/output error)", "DECODER FFmpeg");
  Is("ERROR no H.264 decoder: ffmpeg", "ERROR no H.264 decoder");
  Is("CODEC H.265", "CODEC H.265");
  Is("ENDED the host ended the session", "ENDED the host ended the session");
  Is("ENDED connection failed", "ENDED connection failed");

  Is("LIVE fps=59 kbps=950 ping=41.5 decode=2.2 screen=9.1 gap=140 lost=3 picture=1920x1080",
     "LIVE fps=59 kbps=950 ping=41.5 decode=2.2 screen=9.1 gap=140 lost=3 picture=1920x1080");
  // The other side's lines, by the same rules.
  Is("OTHER LIVE fps=12 name=Maxmustermann", "OTHER LIVE fps=12");
  Is("OTHER CONNECTED 16 host:192.0.2.17:65167", "OTHER CONNECTED host");
  Is("OTHER PEER 416 0 4d61786d75737465726d616e6e", "");
  Is("OTHER Maxmustermann", "");
  Is("OTHER OTHER LIVE fps=12", "");
  Is("OTHER ", "");

  // The two PCs' networks (NET): whole, and never an address, a name or a path in them.
  for (const char* line : {"NET nat=strict stun=yes map=second_router ipv6=no vpn=no",
                           "NET friend nat=normal stun=yes mapped=yes ipv6=yes", "NET help guesses=yes doors=no",
                           "NET code=outdated", "NET map=refused",
                           "NET tried host=2 srflx=2 prflx=0 v6=1 answered=0 heard=0 why=both_strict"}) {
    Is(line, line);
  }
  Is("NET nat=203.0.113.9 map=upnp host=203 x=1 port=50000 why=Maxmustermann", "NET map=upnp host=203");
  Is("NET friend nat=normal stun=203.0.113.9:50000 mapped=[2001:db8::17]:65167 ipv6=2001:db8::17", "NET friend nat=normal");
  Is("NET tried host=192.0.2.17 srflx=12345 why=C:\\Users\\Maxmustermann\\x.txt", "NET tried");
  Is("NET Maxmustermann", "");
  Is("NET 203.0.113.9:50000", "");
  Is("NET", "");
  Is("OTHER NET nat=203.0.113.9 map=upnp", "OTHER NET map=upnp");

  Is("WRITES saved=31 refused=0 last=none", "WRITES saved=31 refused=0 last=none");
  Is("OTHER WRITES saved=3 refused=1 last=backup_failed", "OTHER WRITES saved=3 refused=1 last=backup_failed");
  Is("WRITES saved=3 refused=1 last=Maxmustermann", "");
  Is("WRITES saved=Sparky refused=1 last=none", "");
  Is("WRITES saved=3 last=none", "");
  Is("WRITES last=none refused=2", "");

  // What never goes along.
  Is("CONNECTED 16 host:192.0.2.17:65167 srflx:203.0.113.9:50000", "CONNECTED host srflx");
  Is("CONNECTED 16 prflx:[2001:db8::17]:65167 relay:203.0.113.9:50000", "CONNECTED prflx relay");
  Is("JOIN SKY1-abcdefghijklmnopqrstuvwxyz0123456789", "");
  Is("REPLY SKY1-abcdefghijklmnopqrstuvwxyz0123456789", "");
  Is("PEER 416 0 4d61786d75737465726d616e6e", "");
  Is("FIGURE PICKED Sparky's Spyro", "");
  Is("CAPTURE Maxmustermann's game", "");
  Is("SOUND process 1234", "");
  Is("OWNGAME Maxmustermann", "OWNGAME");
  Is("OWNGAME ready", "OWNGAME ready");
  Is("something nobody knows yet", "");
  Is("", "");
  Is("ERROR can't read C:\\Users\\Maxmustermann\\Figures\\Sparky.bin", "ERROR other");
  Is("ERROR figure: C:\\Users\\Maxmustermann\\Figures\\Sparky.bin", "ERROR figure");
  Is("ERROR no window with \"Maxmustermann\" in its title", "ERROR no window with");
  Is("ENDED Maxmustermann left", "ENDED other");
  Is("DECODER Maxmustermann", "DECODER other");
  Is("CRASH 0xC0000005 in ntdll.dll+0x2E3CB, reading 0xFFFFFFFFFFFFFFF8",
     "CRASH 0xC0000005 in ntdll.dll+0x2E3CB, reading 0xFFFFFFFFFFFFFFF8");
  Is("CRASH from skylanders_coop.exe+0x1234, KERNEL32.DLL+0x17374", "CRASH from skylanders_coop.exe+0x1234, KERNEL32.DLL+0x17374");
  Is("CRASH in C:\\Users\\Someone\\x.dll+0x1", "CRASH");
  Is("CRASH from 192.0.2.7 there", "CRASH");
  Is("CONTROLLER PlayStation", "CONTROLLER PlayStation");
  Is("CONTROLLER none", "CONTROLLER none");
  Is("CONTROLLER Maxmustermanns Pad", "");
  Is("CODEC Maxmustermann", "");
  Is("PICTURE Maxmustermann", "");
  // Inside a line that is allowed: an unknown key, or a known one with something else than a number.
  Is("VIDEO frames=10 name=Maxmustermann kbps=192.0.2.17 shown=Maxmustermann", "VIDEO frames=10");
  Is("GUEST frames=10 sound=203.0.113.9:50000 lost=12345678901234", "GUEST frames=10");
  Is("RATE Maxmustermann", "");

  std::printf(failed ? "%d failed\n" : "all good\n", failed);
  return failed != 0;
}
