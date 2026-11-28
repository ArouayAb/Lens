import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { afterEach, beforeEach, describe, it } from "node:test";
import { FakeEngine } from "../support/FakeEngine.ts";

const main = new URL("../../src/cli/main.ts", import.meta.url).pathname;
const program = new URL("../support/fake-program.ts", import.meta.url).pathname;

function zoom(args: string[], env: Record<string, string> = {}): Promise<{ code: number; out: string; err: string }> {
  return new Promise((resolve) => {
    const child = spawn(process.execPath, [main, ...args], { env: { ...process.env, ZOOM_SOCKET: "", ...env } });
    let out = "";
    let err = "";
    child.stdout.on("data", (chunk: Buffer) => (out += chunk));
    child.stderr.on("data", (chunk: Buffer) => (err += chunk));
    child.on("close", (code) => resolve({ code: code ?? -1, out, err }));
  });
}

describe("the command line", () => {
  let engine: FakeEngine;
  beforeEach(async () => {
    engine = await FakeEngine.start();
  });
  afterEach(async () => {
    await engine.close();
  });

  it("lists the methods of the engine with their role and summary, as the engine described them", async () => {
    const { code, out } = await zoom(["methods", "--socket", engine.socketPath]);
    assert.equal(code, 0);
    assert.match(out, /test\.echo\s+observer\s+Answers with its params\./);
    assert.match(out, /test\.step\s+controller\s+Runs a number of frames/);
  });

  it("takes the socket from the environment too, and describes one method with its schema", async () => {
    const { code, out } = await zoom(["describe", "test.step"], { ZOOM_SOCKET: engine.socketPath });
    assert.equal(code, 0);
    const method = JSON.parse(out) as { name: string; role: string; params: { required: string[] } };
    assert.equal(method.name, "test.step");
    assert.equal(method.role, "controller");
    assert.deepEqual(method.params.required, ["frames"]);
  });

  it("calls a method with params given as JSON and prints the result", async () => {
    const { code, out } = await zoom(["call", "test.echo", '{"text":"hi"}', "--socket", engine.socketPath]);
    assert.equal(code, 0);
    assert.deepEqual(JSON.parse(out), { echo: { text: "hi" } });
  });

  it("prints the events that come while a call runs on standard error, and the result on standard output", async () => {
    const { code, out, err } = await zoom(["call", "test.step", '{"frames":8}', "--socket", engine.socketPath]);
    assert.equal(code, 0);
    assert.equal(JSON.parse(out).frame, "8");
    assert.match(err, /event .*"kind":"progress"/);
  });

  it("saves the pictures of a call into the folder it is given, and says where", async () => {
    const dir = fs.mkdtempSync(path.join("/tmp", "zoomo-"));
    const { code, out } = await zoom(["call", "test.picture", "--out", dir, "--socket", engine.socketPath]);
    assert.equal(code, 0);
    const files = (JSON.parse(out) as { files: string[] }).files;
    assert.equal(files.length, 2);
    assert.ok(files[0]!.endsWith(".png"));
    assert.equal(fs.readFileSync(files[0]!).subarray(1, 4).toString(), "PNG");
    fs.rmSync(dir, { recursive: true });
  });

  it("exits 1 and prints the engine's error, with its advice, when the engine refuses", async () => {
    const { code, out, err } = await zoom(["call", "test.fail", "--socket", engine.socketPath]);
    assert.equal(code, 1);
    assert.equal(out, "");
    const error = (JSON.parse(err) as { error: { name: string; message: string; data: unknown } }).error;
    assert.equal(error.name, "bad_entity");
    assert.match(error.message, /pick one from the list/);
  });

  it("exits 1 when the method does not exist, naming the ones that do", async () => {
    const { code, err } = await zoom(["call", "test.eco", "--socket", engine.socketPath]);
    assert.equal(code, 1);
    assert.match(err, /unknown_method/);
    assert.match(err, /similar: test\.echo/);
  });

  it("exits 1 when there is nobody at the socket, and says what to do", async () => {
    const { code, err } = await zoom(["methods", "--socket", "/tmp/zoom-nobody-here"]);
    assert.equal(code, 1);
    assert.match(err, /not_connected/);
    assert.match(err, /--inspect/);
  });

  it("exits 2 with the usage when it is used wrongly: no command, no socket, bad JSON, an unknown command", async () => {
    for (const args of [[], ["methods"], ["call"], ["frobnicate"], ["describe"], ["call", "test.echo", "{not json", "--socket", engine.socketPath], ["launch"], ["call", "--socket"]]) {
      const { code, err, out } = await zoom(args);
      assert.equal(code, 2, `zoom ${args.join(" ")}`);
      assert.match(err + out, /zoom/);
    }
  });

  it("prints its help and exits 0", async () => {
    const { code, out } = await zoom(["help"]);
    assert.equal(code, 0);
    assert.match(out, /zoom launch/);
    assert.match(out, /ZOOM_SOCKET/);
  });

  it("launches a program that stays running after the command ends, and prints its socket", async () => {
    const socket = path.join("/tmp", `zoom-cli-${process.pid}.sock`);
    const { code, out, err } = await zoom(["launch", "--socket", socket, "--", process.execPath, program]);
    assert.equal(code, 0);
    assert.equal(out.trim(), socket);
    const pid = Number(/pid (\d+)/.exec(err)?.[1]);
    assert.ok(pid > 0);
    try {
      process.kill(pid, 0); // still there after the command ended
      const call = await zoom(["call", "test.echo", "{}", "--socket", socket]);
      assert.equal(call.code, 0);
    } finally {
      process.kill(pid, "SIGTERM");
    }
  });
});
