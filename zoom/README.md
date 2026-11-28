# Zoom

Zoom is the inspection tooling of Lens: a way to look into a **running** program, pause it, step it by an exact number of frames and read its state, from outside, with a protocol (JSON-RPC 2.0, one JSON object per line, over a Unix socket). The design and the decisions are in the GitHub tickets (epic "Inspection protocol"); this page says only what is here and how the parts fit.

```
zoom/server/   C++, engine-agnostic: protocol/ (messages, framing, schemas), methods/ (the method table), session/ (pause, step, clock, hash), transport/ (connections, roles, the socket server)
zoom/client/   TypeScript: a command line and the MCP adapter (not written yet)
zoom/tests/    the server's own tests, with no engine behind them
```

**The server includes nothing of the engine** (`cmake/CheckZoomIndependence.cmake` fails the build otherwise): an engine uses it through an **adapter** that implements the server's host interfaces and starts it. For Lens the adapter is `internal/engine/runtime/ZoomAdapter.*`, built and linked only with `LENS_INSPECT` (on in every preset but `release`). The client shares nothing with the server but the protocol: it reads `hello` and `describe` and builds what it offers from them.

## Writing an adapter for another engine
1. Link `zoom_server` (it needs only nlohmann/json and POSIX sockets).
2. Implement `Zoom::SessionHost` (`zoom/server/session/SessionHost.hpp`): the frame counter and the clock, quitting, keeping a window alive while held, and a hash of your state.
3. Make a `Zoom::Inspector` with your host and a socket path, and call `atFrameStart()` at the top of every frame: that is the inspection point, where the requests that arrived run, on your thread, between two frames.
4. Add the methods of your game as `ext.<game>.*` in the method table (`Zoom::MethodTable::addExtension`).
