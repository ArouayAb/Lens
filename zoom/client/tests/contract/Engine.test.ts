import assert from "node:assert/strict";
import fs from "node:fs";
import { describe, it } from "node:test";
import { Session } from "../../src/session/Session.ts";

// The contract: the client against a real engine, not the fake. Needs a built Lens program: LENS_HELLO_EXE is the path of lens_hello (CTest gives it; the tests are skipped without it).
const hello = process.env["LENS_HELLO_EXE"];
const options = { skip: hello ? false : "set LENS_HELLO_EXE to the path of lens_hello to run the contract tests" };

async function launch(): Promise<Session> {
  return Session.launch({ command: hello!, args: ["--headless", "--backend", "null"] });
}

describe("the client against a real engine", options, () => {
  it("launches the program held at frame 0, and builds its catalog from what the engine says", async () => {
    const session = await launch();
    assert.equal(session.catalog.protocol, "1.0");
    assert.equal(session.catalog.engine.backend, "null");
    const names = [...session.catalog.methods.keys()];
    for (const name of ["session.state", "session.step", "session.hash", "session.pause", "session.run", "session.quit", "session.setClock", "session.setSeed"]) assert.ok(names.includes(name), name);
    const state = (await session.call("session.state")).result;
    assert.equal(state["state"], "paused");
    assert.equal(state["frame"], "0");
    await session.close();
  });

  it("steps an exact number of frames, with progress events, and gives the same hash for the same steps", async () => {
    const hashes: string[] = [];
    for (let run = 0; run < 2; run++) {
      const session = await launch();
      await session.call("session.setClock", { fixedDelta: 1 / 60 });
      const step = await session.call("session.step", { frames: 100 });
      assert.equal(step.result["frame"], "100");
      assert.equal(session.events.since(0).events.filter((event) => event.kind === "progress").length, 3);
      hashes.push((await session.call("session.hash")).result["hash"] as string);
      await session.close();
    }
    assert.equal(hashes[0], hashes[1]);
    assert.match(hashes[0]!, /^[0-9a-f]{16}$/);
  });

  it("is refused by the engine, with its advice, when the params do not fit the schema it described", async () => {
    const session = await launch();
    await assert.rejects(session.call("session.step", { frames: 0 }), (error: { zoomName?: string; message: string }) => error.zoomName === "bad_params" && /params\.frames/.test(error.message));
    await session.close();
  });

  it("has the picture and measure methods, and on the null backend refuses them as unsupported, saying why", async () => {
    const session = await launch();
    for (const name of ["capture.frame", "measure.pixel", "measure.region", "measure.frame"]) assert.ok(session.catalog.methods.has(name), name);
    await assert.rejects(session.call("capture.frame"), (error: { zoomName?: string; message: string }) => error.zoomName === "unsupported" && /null backend/.test(error.message));
    const frame = (await session.call("measure.frame")).result as { stats: { fps: number } };
    assert.ok("fps" in frame.stats); // the engine's numbers need no picture
    await session.close();
  });

  it("leaves no socket behind when the session ends", async () => {
    const session = await launch();
    const socket = session.socketPath;
    assert.ok(fs.existsSync(socket));
    await session.close();
    assert.equal(fs.existsSync(socket), false);
  });
});
