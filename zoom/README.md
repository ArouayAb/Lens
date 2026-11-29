# Zoom

Zoom is the inspection tooling of Lens: a way to look into a **running** program, pause it, step it by an exact number of frames and read its state, from outside, with a protocol (JSON-RPC 2.0, one JSON object per line, over a Unix socket). The design and the decisions are in the GitHub tickets (epic "Inspection protocol"); this page says only what is here and how the parts fit.

```
zoom/server/   C++, engine-agnostic: protocol/ (messages, framing, schemas), methods/ (the method table), session/ (pause, step, clock, hash), transport/ (connections, roles, the socket server)
zoom/client/   TypeScript (Node 24 or later, `mise run zoom:setup` installs its packages): the command line and the MCP server
zoom/tests/    the server's own tests, with no engine behind them
```

**The server includes nothing of the engine** (`cmake/CheckZoomIndependence.cmake` fails the build otherwise): an engine uses it through **adapters**, one for each host interface the server asks for (`Zoom<Role>Adapter` adapts `<Role>Host`), and starts it. For Lens they are in `internal/engine/zoom/`, built and linked only with `LENS_INSPECT` (on in every preset but `release`): `ZoomSessionAdapter` (`SessionHost`: frame, clock, quit, hash, modes), `ZoomFrameAdapter` (`FrameHost`: capture, PNG, statistics) and `ZoomTraceAdapter` (`TraceHost`: the telemetry core's topics and records). The adapters are passive: the server calls them at the inspection point, on the engine's thread, and they never send or receive anything themselves. The chain is: engine internals, the adapters, the server (`zoom/server/`), the client (`zoom/client/`). The client shares nothing with the server but the protocol: it reads `hello` and `describe` and builds what it offers from them.

## Writing an adapter for another engine
1. Link `zoom_server` (it needs only nlohmann/json and POSIX sockets).
2. Implement `Zoom::SessionHost` (`zoom/server/session/SessionHost.hpp`): the frame counter and the clock, quitting, keeping a window alive while held, and a hash of your state.
3. Make a `Zoom::Inspector` with your host and a socket path, and call `atFrameStart()` at the top of every frame: that is the inspection point, where the requests that arrived run, on your thread, between two frames.
3a. An engine that has a log tells it to the server with `Inspector::eventLog()->logLine(level, text, now)` (from any thread) and `Inspector::emit(kind, data)` for the events it has (`hitch`...): `events.read` and `engine.log` read them and every answer carries the `warnings`.
3b. To let a client read what your engine decided, implement `Zoom::TraceHost` (`zoom/server/trace/TraceHost.hpp`: the topics, turning them on, the records of the frames you remember) and pass it to the Inspector: `trace.topics`, `trace.enable`, `trace.query` and `trace.subscribe` are then in the table.
4. Add the methods of your game as `ext.<game>.*` in the method table (`Zoom::MethodTable::addExtension`).

## Using it

Start a program held at its first frame, and look into it:

```
mise run zoom -- launch -- ./build/lens_hello --headless --backend null     # prints the socket, for example /tmp/zoom-1234-1.sock
export ZOOM_SOCKET=/tmp/zoom-1234-1.sock
mise run zoom -- methods                                # every method the program has, with its role: made from what it says about itself
mise run zoom -- describe session.step                  # one method's schema and example
mise run zoom -- call session.step '{"frames":60}'      # progress events on standard error, the result on standard output
mise run zoom -- call session.hash
mise run zoom -- call capture.frame '{"width":640,"height":360}' --out /tmp/shots     # a picture of the scene as it is now, saved as a PNG (needs a GPU backend: not --backend null)
mise run zoom -- call measure.region '{"rect":{"x":0,"y":0,"width":640,"height":120},"stat":["mean","p50"]}'   # brightness of a region, as light
mise run zoom -- call session.setInspectMode '{"mode":"Watch"}'    # from Watch the renderer keeps a thumbnail of every frame
mise run zoom -- call session.step '{"frames":120}'
mise run zoom -- call analyze.temporal '{"threshold":0.05}'        # where and when the picture jumped, by numbers (a lamp that turned on, a flicker)
mise run zoom -- call assert.record '{"golden":"start"}'           # keep the picture as it is now, in the folder goldens (--inspect-goldens DIR)
mise run zoom -- call assert.image '{"golden":"start","tolerance":{"channel":2,"pixels":10}}'   # fails with a heatmap of where it differs
mise run zoom -- call world.get '{"name":"Floor"}'                  # the entity as the entry of a scene file
mise run zoom -- call world.set '{"entity":3,"patch":{"transform":{"position":[0,2,0]}}}'   # move it; the next capture shows it
mise run zoom -- call world.query '{"near":{"point":[0,0,0],"radius":5}}'
mise run zoom -- call camera.set '{"position":[0,8,8],"target":[0,0,0]}'   # draw from here until camera.clear
mise run zoom -- call capture.sheet '{"every":20,"count":12,"columns":4,"scale":0.3}' --out /tmp/shots   # twelve frames in one picture, the frame numbers on them
mise run zoom -- call plan.run '{"steps":[{"step":60},{"capture":"frame","params":{"width":320,"height":180}},{"measure":"frame"}]}'   # a plan: steps in one request, one answer with every result
mise run zoom -- call session.quit
```
Pictures that a call returns are saved to the folder given with `--out` and their paths are printed. Exit codes: 0 done, 1 the engine refused (its error, with the advice, is printed), 2 wrong use.

## Using it from Claude (MCP)

```
claude mcp add zoom -- node /path/to/Lens/zoom/client/src/mcp/main.ts
```
The server starts with five tools: `zoom_launch` (start a program held at its first frame and attach), `zoom_attach` (join a program that is running with `--inspect PATH`), `zoom_close`, `zoom_status` and `zoom_call`. Once an engine is attached, **one tool appears for each method the engine describes**
(`session.step` becomes `session_step`, with the engine's own schema and description), the client is told the list changed, and a long call reports its progress. The engine's events are the resource `zoom://events` (read `zoom://events?since=N` for what came after a cursor).
`--attach SOCKET` (or `ZOOM_SOCKET`) attaches at the start. A program started by `zoom_launch` ends when the session is closed; one that was attached is left running.

The client names no method: a test fails if its source does. What it offers is what the engine says in `hello` and `describe`, so a new method of the engine is a new tool with no change here.
