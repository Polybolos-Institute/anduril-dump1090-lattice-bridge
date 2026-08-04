# anduril-dump1090-lattice-bridge

## Status & recognition (factual)

> Independent Polybolos Institute sample (not an Anduril product).  
> OASW(SO/LIC) Jul 2026 **Selected** (technically meritorious; under evaluation/consideration).  
> AFRL Apr 2026: RQ portfolio share (Col Rondeau) + Control Science Center exchange (Weintraub; “state of the art” / partnership / SBIR language in correspondence). Attributed dialogue.  
> TRL 5 Decision-C2 lineage · Lattice sandbox / interop sample · Inquiries: mark.brown@polybolos.org · CAGE 1AVY9 · UEI RUSHH9B2UQV3

**dump1090-fa / readsb** `aircraft.json` -> Anduril Lattice entities (Windows / WinHTTP).

Door only. No C2 / ROE. Uses shared
[anduril-lattice-rest-winhttp](https://github.com/Polybolos-Institute/anduril-lattice-rest-winhttp).

Built by [Polybolos Institute](https://www.polybolos.org).
**Independent sample - not an Anduril product.**

## Credentials

| Piece | Required? |
|-------|-----------|
| Lattice `LATTICE_*` | Yes |
| dump1090 account | **No** - local HTTP `aircraft.json` only |

## Build

```powershell
cd cpp
cmake -B build -A x64
cmake --build build --config Release
```

## Run

```powershell
.\cpp\build\Release\anduril_dump1090_lattice_bridge.exe --auth-only
.\cpp\build\Release\anduril_dump1090_lattice_bridge.exe --sim --once
.\cpp\build\Release\anduril_dump1090_lattice_bridge.exe --once
# default URL http://127.0.0.1:8080/data/aircraft.json
```

## Related doors

- [anduril-lattice-rest-winhttp](https://github.com/Polybolos-Institute/anduril-lattice-rest-winhttp)
- [anduril-opensky-lattice-bridge](https://github.com/Polybolos-Institute/anduril-opensky-lattice-bridge)
- [anduril-lattice-stream-watcher](https://github.com/Polybolos-Institute/anduril-lattice-stream-watcher)


## License

MIT - see [LICENSE](LICENSE).

## Contact

This repository is the open foundation (MIT).

Polybolos Institute also maintains a proprietary catalog of additional capabilities that are not published here. Contact us to discuss production deployment and commercial licensing.

mark.brown@polybolos.org · https://www.polybolos.org
