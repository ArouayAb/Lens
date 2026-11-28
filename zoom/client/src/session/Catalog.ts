import type { Connection } from "../protocol/Connection.ts";

export interface MethodDescription {
  name: string;
  since: string;
  summary: string;
  role: "observer" | "controller";
  deprecated?: boolean;
  params: Record<string, unknown>; // a JSON schema
  result: Record<string, unknown>;
  errors: string[];
  examples: { params: Record<string, unknown>; result: Record<string, unknown> }[];
}

export interface EngineInfo {
  version: string;
  backend: string;
  gpu: string;
  build: string;
}

// What an engine says about itself: who it is, what role this connection has, and every method with its schema. Everything the command line and the MCP server offer comes from here.
export interface Catalog {
  protocol: string;
  engine: EngineInfo;
  role: "observer" | "controller";
  capabilities: Record<string, unknown>;
  limits: Record<string, unknown>;
  methods: Map<string, MethodDescription>;
}

export async function loadCatalog(connection: Connection, role: "observer" | "controller", clientName = "zoom"): Promise<Catalog> {
  const hello = (await connection.request("hello", { client: { name: clientName }, protocols: ["1.0"], role, orObserver: true })).result as {
    protocol: string;
    engine: EngineInfo;
    role: "observer" | "controller";
    capabilities: Record<string, unknown>;
    limits: Record<string, unknown>;
    methods: { name: string }[];
  };
  const described = await Promise.all(hello.methods.map((method) => connection.request("describe", { method: method.name })));
  const methods = new Map<string, MethodDescription>();
  for (const reply of described) {
    const description = reply.result as unknown as MethodDescription;
    methods.set(description.name, description);
  }
  return { protocol: hello.protocol, engine: hello.engine, role: hello.role, capabilities: hello.capabilities, limits: hello.limits, methods };
}
