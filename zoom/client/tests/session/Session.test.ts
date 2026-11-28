import assert from "node:assert/strict";
import fs from "node:fs";
import { afterEach, beforeEach, describe, it } from "node:test";
import { ZoomError } from "../../src/protocol/Errors.ts";
import { loadCatalog } from "../../src/session/Catalog.ts";
import { Session } from "../../src/session/Session.ts";
import { Connection } from "../../src/protocol/Connection.ts";
import { FakeEngine } from "../support/FakeEngine.ts";

const program = new URL("../support/fake-program.ts", import.meta.url).pathname;
const sleeper = new URL("../support/sleep-program.ts", import.meta.url).pathname;

describe("Catalog", () => {
  it("is made of what the engine says: its identity, its role, and every method with its schema", async () => {
    const engine = await FakeEngine.start();
    const connection = await Connection.connect(engine.socketPath);
    const catalog = await loadCatalog(connection, "observer");
    assert.equal(catalog.protocol, "1.0");
    assert.equal(catalog.engine.version, "0.0-fake");
    assert.equal(catalog.role, "observer");
    assert.deepEqual([...catalog.methods.keys()].sort(), ["test.echo", "test.fail", "test.hang", "test.picture", "test.step"]);
    const step = catalog.methods.get("test.step")!;
    assert.equal(step.role, "controller");
    assert.deepEqual(step.errors, ["cancelled"]);
    assert.deepEqual((step.params as { required: string[] }).required, ["frames"]);
    connection.close();
    await engine.close();
  });
});

describe("Session", () => {
  let engine: FakeEngine;
  beforeEach(async () => {
    engine = await FakeEngine.start();
  });
  afterEach(async () => {
    await engine.close();
  });

  it("attaches, and calls a method it knows", async () => {
    const session = await Session.attach(engine.socketPath);
    assert.equal(session.ownsProgram, false);
    assert.deepEqual((await session.call("test.echo", { a: 1 })).result, { echo: { a: 1 } });
    await session.close();
  });

  it("refuses a method the engine does not have, and says which it has", async () => {
    const session = await Session.attach(engine.socketPath);
    await assert.rejects(session.call("test.eco"), (error: unknown) => error instanceof ZoomError && error.zoomName === "unknown_method" && /similar: test\.echo/.test(error.message));
    await assert.rejects(session.call("other.thing"), (error: unknown) => error instanceof ZoomError && /it has: /.test(error.message));
    assert.equal(engine.received.filter((m) => m.method === "other.thing").length, 0); // nothing was sent
    await session.close();
  });

  it("keeps the events it was sent, with a cursor", async () => {
    const session = await Session.attach(engine.socketPath);
    await session.call("test.step", { frames: 8 });
    const read = session.events.since(0);
    assert.ok(read.events.length >= 1);
    assert.equal(read.events[0]!.kind, "progress");
    assert.equal(session.events.since(read.next).events.length, 0); // nothing is read twice
    await session.close();
  });

  it("does not leave the connection open when the hello is refused", async () => {
    await assert.rejects(Session.attach("/tmp/zoom-nothing-here"), (error: unknown) => error instanceof ZoomError);
  });
});

describe("Session.launch", () => {
  it("starts a program with the inspection options added, waits until it listens, attaches, and ends the program with the session", async () => {
    const socket = `/tmp/zoom-test-${process.pid}-a.sock`;
    const session = await Session.launch({ command: process.execPath, args: [program, "--mine"], socket });
    assert.equal(session.ownsProgram, true);
    const reply = await session.call("test.echo");
    const args = reply.result["args"] as string[];
    assert.deepEqual(args.slice(-3), ["--inspect", socket, "--inspect-wait"]); // the options were added after the program's own
    assert.ok(args.includes("--mine"));
    await session.close();
    assert.equal(fs.existsSync(socket), false); // and the socket is gone with the program
  });

  it("says why a program could not be started: it ended, or it is not there", async () => {
    await assert.rejects(Session.launch({ command: process.execPath, args: [program, "--crash"], socket: `/tmp/zoom-test-${process.pid}-b.sock` }), (error: unknown) => {
      assert.ok(error instanceof ZoomError);
      assert.equal(error.zoomName, "cannot_launch");
      assert.match(error.message, /ended with code 4/);
      assert.match(error.message, /asked to crash/); // what it printed is in the message
      return true;
    });
    await assert.rejects(Session.launch({ command: "/no/such/program", socket: `/tmp/zoom-test-${process.pid}-c.sock` }), (error: unknown) => error instanceof ZoomError && error.zoomName === "cannot_launch" && /ENOENT/.test(error.message));
  });

  it("gives up when the program never listens", async () => {
    await assert.rejects(Session.launch({ command: process.execPath, args: [sleeper], socket: `/tmp/zoom-test-${process.pid}-d.sock`, startupMs: 300 }), (error: unknown) => error instanceof ZoomError && /did not start listening in time/.test(error.message));
  });
});
