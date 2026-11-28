// A program that behaves like an engine started by `zoom launch`: it reads --inspect PATH from its command line, listens there with the fake engine, and ends on SIGTERM. For the tests of launching.
import { FakeEngine, type FakeMethod } from "./FakeEngine.ts";
import net from "node:net";
import fs from "node:fs";

const at = process.argv.indexOf("--inspect");
const socketPath = process.argv[at + 1];
if (at < 0 || !socketPath) {
  process.stderr.write("no --inspect given\n");
  process.exit(3);
}
if (process.argv.includes("--crash")) {
  process.stderr.write("fake-program: cannot start (asked to crash)\n");
  process.exit(4);
}
// Listen at the given path (the fake engine makes its own folder, so a plain server is used here).
const methods: FakeMethod[] = [{ name: "test.echo", role: "observer", summary: "Answers with its params.", params: { type: "object" }, result: { type: "object" }, run: (params, { reply }) => reply({ echo: params, args: process.argv.slice(2) }) }];
const engine = await FakeEngine.start(methods);
fs.rmSync(socketPath, { force: true });
const proxy = net.createServer((client) => {
  const upstream = net.createConnection({ path: engine.socketPath });
  client.pipe(upstream);
  upstream.pipe(client);
  client.on("error", () => upstream.destroy());
  upstream.on("error", () => client.destroy());
});
proxy.listen(socketPath);
process.on("SIGTERM", () => process.exit(0));
