# Freedom Fighters Split Screen (unofficial mod)

Two players on one PC, split screen, through the whole Freedom Fighters campaign.
**Unofficial.** Not made or supported by IO Interactive or Square Enix. You need your own copy of the game.

Dos jugadores en un PC, pantalla dividida, durante toda la campaña de Freedom Fighters.
**No oficial.** No está hecho ni apoyado por IO Interactive ni Square Enix. Necesitas tu propio juego.

- **Guía en español:** [docs/GUIA.md](docs/GUIA.md)
- **Guide in English:** [docs/GUIDE.md](docs/GUIDE.md)

## Which game / Qué juego

Only the **Steam** version of Freedom Fighters (app 1347780), `Freedom.Exe` with SHA-256
`b05ca73c44474320e1b7321c24be66270f1de2a0686b063b6cb18e9ed21de9c9`. The setup checks it and changes nothing on any other version
(the 2003 CD version has different code and does not work).

Solo la versión de **Steam**. El instalador lo comprueba y no cambia nada en otras versiones (la versión en CD de 2003 no funciona).

## What is in this repository

- `src/`: the mod, a replacement `eax.dll` that loads the game's own one (kept as `eax_orig.dll`). C, 32-bit.
- `setup/`: the setup program (C#, .NET Framework 4, no install needed).
- `build.bat`: builds both. Needs Visual Studio with the C++ x86 tools and Node.js.

No file, picture or sound of the game is in this repository or in the release. The replacement flags are drawn by the mod on the
player's PC and shaded with the player's own game texture.

## License

MIT, see [LICENSE](LICENSE).
