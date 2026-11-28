import { Server } from "@modelcontextprotocol/sdk/server/index.js";
import { CallToolRequestSchema, ListResourcesRequestSchema, ListResourceTemplatesRequestSchema, ListToolsRequestSchema, ReadResourceRequestSchema } from "@modelcontextprotocol/sdk/types.js";
import type { EngineEvent } from "../protocol/Connection.ts";
import { ZoomError } from "../protocol/Errors.ts";
import { Session, type Role } from "../session/Session.ts";
import { contentOf, progressOf, toolFor, toolNameOf, type Content, type ToolDefinition } from "./Tools.ts";

// What the server tells every client when it connects. It is about how to use Zoom, and names no method of any engine: the engine's own methods are in the tools made from what it describes.
export const instructions = [
  "Zoom lets you look into and drive a running program that has an inspection server (a Lens game or engine).",
  "1. Start with zoom_launch (starts the program held at its first frame; it ends with the session) or zoom_attach (a program already running with --inspect PATH). Then one tool appears for each method the program describes: read their descriptions, they are the program's own. If a tool you expect is missing, the program does not have that method (zoom_status lists them).",
  "2. Every method has a role: observer methods only read, controller methods change the program. You attach as controller unless you ask for observer.",
  "3. For results that repeat, fix the program's clock before you step it (if it has a method for that) and step by an exact number of frames: the same steps then give the same state, which a hash method (if it has one) can show.",
  "4. A program started held at its first frame has drawn nothing yet: it is waiting for you, not stuck. Step it or let it run.",
  "5. A long call reports progress, and cancelling a call cancels it in the program. A refused call returns an error with a code, a name, a message and data: read the message, it says what to do.",
  "6. zoom_close ends a program that zoom_launch started, and leaves one that was attached running. The program's events are the resource zoom://events (zoom://events?since=N for what came after a cursor).",
  "7. Release builds of the program have no inspection server: use a debug, profile or sanitizer build.",
].join("\n");

const roleSchema = { type: "string", enum: ["controller", "observer"], description: "controller may change the engine; observer only reads (default controller)" };

// The tools that are always there: they open and close the conversation with an engine. The rest of the tools appear when an engine is attached, one for each method it describes.
const sessionTools: ToolDefinition[] = [
  {
    name: "zoom_launch",
    description: "Starts a program that has the inspection server (a Lens program, or any engine with Zoom) held at its first frame, and attaches to it. The program ends when the session is closed. Then the tools of its methods appear.",
    inputSchema: {
      type: "object",
      required: ["command"],
      properties: {
        command: { type: "string", description: "the program to start (a path)" },
        args: { type: "array", items: { type: "string" }, description: "its options; the inspection options are added for you" },
        cwd: { type: "string", description: "the folder to start it in" },
        role: roleSchema,
      },
    },
  },
  {
    name: "zoom_attach",
    description: "Attaches to a program that is already running with --inspect PATH. It is left running when the session is closed. Then the tools of its methods appear.",
    inputSchema: { type: "object", required: ["socket"], properties: { socket: { type: "string", description: "the socket file the program listens on" }, role: roleSchema } },
  },
  { name: "zoom_close", description: "Ends the session: a program that zoom_launch started is ended; one that was attached is left running. The tools of its methods go away.", inputSchema: { type: "object", properties: {} } },
  { name: "zoom_status", description: "Says whether a session is open, which engine it is, what role it has, and which methods it has.", inputSchema: { type: "object", properties: {} }, annotations: { readOnlyHint: true } },
  {
    name: "zoom_call",
    description: "Calls any method of the attached engine by its name with its params. The same as the tool made for that method; useful when the list of tools was not refreshed.",
    inputSchema: { type: "object", required: ["method"], properties: { method: { type: "string" }, params: { type: "object" } } },
  },
];

type Handler = (args: Record<string, unknown>, signal: AbortSignal, progress: (event: EngineEvent) => void) => Promise<Content[]>;

// The MCP server: it lets a model hold a live session with an engine. It is made of what the engine says about itself (hello and describe) and has no knowledge of any method, scene or asset.
export class ZoomMcpServer {
  readonly server: Server;
  private session: Session | undefined;

  constructor() {
    this.server = new Server({ name: "lens-zoom", version: "0.1.0" }, { capabilities: { tools: { listChanged: true }, resources: { listChanged: true } }, instructions });
    this.server.setRequestHandler(ListToolsRequestSchema, () => ({ tools: this.tools() }));
    this.server.setRequestHandler(CallToolRequestSchema, async (request, extra) => {
      const { name, arguments: args = {} } = request.params;
      const token = request.params._meta?.progressToken;
      // The progress notifications are sent before the result is: they are waited for, so that the client does not get the result first and drop the last of them.
      const sending: Promise<void>[] = [];
      const forward = (event: EngineEvent): void => {
        const progress = event.kind === "progress" ? progressOf(event) : undefined;
        if (token !== undefined && progress) sending.push(extra.sendNotification({ method: "notifications/progress", params: { progressToken: token, ...progress, message: JSON.stringify(event) } }));
      };
      try {
        const content = await this.dispatch(name, args, extra.signal, forward);
        await Promise.all(sending);
        return { content };
      } catch (error) {
        await Promise.allSettled(sending);
        if (error instanceof ZoomError) return { isError: true, content: [{ type: "text", text: JSON.stringify({ error: error.toJSON() }, null, 2) }] };
        throw error;
      }
    });
    this.server.setRequestHandler(ListResourcesRequestSchema, () => ({
      resources: this.session ? [{ uri: "zoom://events", name: "events", description: "the engine's latest events (the newest 200)", mimeType: "application/json" }] : [],
    }));
    this.server.setRequestHandler(ListResourceTemplatesRequestSchema, () => ({
      resourceTemplates: [{ uriTemplate: "zoom://events?since={cursor}", name: "events since a cursor", description: "the events after a cursor; each read returns `next`, the cursor to give next time", mimeType: "application/json" }],
    }));
    this.server.setRequestHandler(ReadResourceRequestSchema, (request) => {
      const url = new URL(request.params.uri);
      if (url.protocol !== "zoom:" || url.hostname !== "events") throw new Error(`there is no resource ${request.params.uri}`);
      const since = Number(url.searchParams.get("since") ?? "0");
      const found = this.session?.events.since(Number.isFinite(since) ? since : 0) ?? { events: [], next: 0, lost: false };
      return { contents: [{ uri: request.params.uri, mimeType: "application/json", text: JSON.stringify({ ...found, attached: this.session !== undefined }, null, 2) }] };
    });
  }

  // For a program that starts the MCP server with an engine already chosen.
  async attach(socket: string, role: Role): Promise<void> {
    await this.open(await Session.attach(socket, role));
  }

  async shutdown(): Promise<void> {
    await this.session?.close();
    this.session = undefined;
  }

  private tools(): ToolDefinition[] {
    const generated = this.session ? [...this.session.catalog.methods.values()].map(toolFor) : [];
    const taken = new Set(sessionTools.map((tool) => tool.name));
    return [...sessionTools, ...generated.filter((tool) => !taken.has(tool.name))];
  }

  private async open(session: Session): Promise<void> {
    await this.session?.close();
    this.session = session;
    session.connection.once("close", () => {
      if (this.session === session) {
        this.session = undefined;
        void this.changed();
      }
    });
    await this.changed();
  }

  private async changed(): Promise<void> {
    try {
      await this.server.sendToolListChanged();
      await this.server.sendResourceListChanged();
    } catch {
      // no client is connected (yet, or any more)
    }
  }

  private requireSession(): Session {
    if (!this.session) throw new ZoomError({ code: -32001, name: "not_connected", message: "no engine is attached: call zoom_launch (to start a program) or zoom_attach (to join one that is running) first" });
    return this.session;
  }

  private readonly handlers = new Map<string, Handler>([
    [
      "zoom_launch",
      async (args) => {
        const session = await Session.launch({ command: String(args["command"]), args: (args["args"] as string[] | undefined) ?? [], ...(args["cwd"] ? { cwd: String(args["cwd"]) } : {}), role: (args["role"] as Role | undefined) ?? "controller" });
        await this.open(session);
        return this.statusContent();
      },
    ],
    [
      "zoom_attach",
      async (args) => {
        await this.open(await Session.attach(String(args["socket"]), (args["role"] as Role | undefined) ?? "controller"));
        return this.statusContent();
      },
    ],
    [
      "zoom_close",
      async () => {
        await this.shutdown();
        await this.changed();
        return [{ type: "text", text: "the session is closed" }];
      },
    ],
    ["zoom_status", async () => this.statusContent()],
    ["zoom_call", async (args, signal, progress) => this.call(String(args["method"]), (args["params"] as Record<string, unknown> | undefined) ?? {}, signal, progress)],
  ]);

  private statusContent(): Content[] {
    if (!this.session) return [{ type: "text", text: JSON.stringify({ attached: false }) }];
    const { catalog } = this.session;
    return [{ type: "text", text: JSON.stringify({ attached: true, socket: this.session.socketPath, ownsProgram: this.session.ownsProgram, engine: catalog.engine, role: catalog.role, protocol: catalog.protocol, methods: [...catalog.methods.keys()] }, null, 2) }];
  }

  private async call(method: string, params: Record<string, unknown>, signal: AbortSignal, progress: (event: EngineEvent) => void): Promise<Content[]> {
    const session = this.requireSession();
    session.connection.on("event", progress);
    try {
      return contentOf(await session.call(method, params, { signal }));
    } finally {
      session.connection.off("event", progress);
    }
  }

  private async dispatch(name: string, args: Record<string, unknown>, signal: AbortSignal, progress: (event: EngineEvent) => void): Promise<Content[]> {
    const handler = this.handlers.get(name);
    if (handler) return handler(args, signal, progress);
    const session = this.requireSession();
    for (const method of session.catalog.methods.keys()) {
      if (toolNameOf(method) === name) return this.call(method, args, signal, progress);
    }
    throw new Error(`there is no tool ${name}`);
  }
}
