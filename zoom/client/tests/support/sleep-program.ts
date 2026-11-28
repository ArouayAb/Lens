// A program that starts and never listens: for the test that gives up waiting.
setTimeout(() => undefined, 30000);
process.on("SIGTERM", () => process.exit(0));
