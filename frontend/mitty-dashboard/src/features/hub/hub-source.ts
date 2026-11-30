import type {
  ConnectionStatus,
  HistoryPoint,
  Metric,
  Node,
  Part,
  PartsDataSource,
  PartsSnapshot,
  ReadingValue,
} from "@/features/parts/types";
import { getHubToken, HubAuthError, notifyHubAuthLost } from "./token.ts";

// <wire-types>
// Shapes returned by the hub API. Only the fields this adapter reads.
interface WireReading { property: string; value: number | null; unit: string; reason: string | null }
interface WireActorState { desired: string; reported: string | null; pending: boolean; safeState: string; maxRunSeconds: number | null }
interface WirePart { id: string; name: string; kind: "sensor" | "actor"; partTypeId: string; budId: string; online: boolean; buildIds: string[]; readings: WireReading[]; actorState: WireActorState | null }
interface WireBud { id: string; name: string; online: boolean; partIds: string[] }
interface WireBuild { id: string; name: string; partIds: string[] }
interface WireFault { message: string }
interface WireSpace { generatedAt: string; hub: { hubId: string; name: string }; buds: WireBud[]; parts: WirePart[]; builds: WireBuild[]; faults: WireFault[] }
interface WirePoint { at: string; value: number | string | null; source?: string }
interface WireHistory { points: WirePoint[] }
interface WireCommand { id: string; status: string; reason: string | null }
type ParsedBody = { message?: unknown } | null;
type BuildNames = Map<string, string>;
// </wire-types>

/** The hub needs a duration for every "on" request. The dashboard's On/Off control has no duration field yet. */
export const MANUAL_RUN_SECONDS = 10;
const HISTORY_MS = 24 * 60 * 60 * 1000;
const COMMAND_WAIT_MS = 6000;
const COMMAND_POLL_MS = 300;
const COMMAND_TTL_MS = 10000;

const FAILURE_TEXT: Record<string, string> = {
  bud_offline: "The bud went offline before it confirmed.",
  superseded: "A newer request replaced this one.",
  not_confirmed_in_time: "The bud did not confirm in time, so the hub cancelled the request.",
};

function sentence(text: string) {
  return text.charAt(0).toUpperCase() + text.slice(1);
}

function humanize(id: string) {
  return sentence(id.replace(/[-_]+/g, " "));
}

function randomKey() {
  // crypto.randomUUID() needs HTTPS, and a hub on a home network is usually plain HTTP.
  const bytes = new Uint8Array(16);
  crypto.getRandomValues(bytes);
  return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
}

function sleep(ms: number) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function connection(part: WirePart): ConnectionStatus {
  if (!part.online) return "offline";
  if (part.kind === "sensor" && part.readings[0]?.reason === "never_reported") return "unknown";
  return "online";
}

function sensorMetric(reading: WireReading, history: HistoryPoint[]): Metric {
  const percent = reading.unit === "%";
  return {
    id: reading.property,
    label: sentence(reading.property),
    kind: "reading",
    value: reading.value,
    unit: reading.unit || undefined,
    format: percent ? "level" : "line",
    ...(percent ? { min: 0, max: 100 } : {}),
    history,
  };
}

function actorMetric(state: WireActorState, history: HistoryPoint[]): Metric {
  return {
    id: "power",
    label: "Power",
    kind: "control",
    value: state.reported,  // null means the hub does not know the actual state
    usual: state.safeState,
    options: [
      { value: "off", label: "Off" },
      { value: "on", label: `On (${MANUAL_RUN_SECONDS} s)` },
    ],
    format: "band",
    writable: true,
    history,
  };
}

function toPart(part: WirePart, buildNames: BuildNames, history: HistoryPoint[]): Part {
  const metrics = part.kind === "sensor"
    ? part.readings.map((reading) => sensorMetric(reading, history))
    : part.actorState ? [actorMetric(part.actorState, history)] : [];
  return {
    id: part.id,
    name: part.name,
    type: humanize(part.partTypeId),
    kind: part.kind,
    status: connection(part),
    nodeId: part.budId,
    socket: part.id,
    usedBy: part.buildIds.map((id) => buildNames.get(id) ?? id),
    metrics,
  };
}

function toNode(bud: WireBud, parts: WirePart[]): Node {
  const fallbackActions = parts.flatMap((p) => {
    if (p.budId !== bud.id || p.kind !== "actor" || !p.actorState) return [];
    const name = p.name.toLowerCase();
    return [
      `Turn ${name} ${p.actorState.safeState} if the hub connection is lost`,
      ...(p.actorState.maxRunSeconds ? [`Limit ${name} to ${p.actorState.maxRunSeconds} seconds per run`] : []),
    ];
  });
  return {
    id: bud.id,
    name: bud.name,
    status: bud.online ? "online" : "offline",
    sockets: bud.partIds.map((partId, index) => ({ id: partId, label: `Socket ${index + 1}`, partId })),
    fallbackActions,
  };
}

/**
 * Connects the Parts page to a Mitty hub. Use an empty base URL when the hub serves the dashboard itself.
 * This adapter is the only place that knows the hub's wire format.
 */
export function createHubPartsSource(baseUrl = ""): PartsDataSource {
  // The hub's clock decides whether a command has expired, so use its time rather than this device's.
  let clockOffsetMs = 0;

  async function request(path: string, init?: RequestInit): Promise<unknown> {
    const token = getHubToken();
    if (!token) {
      notifyHubAuthLost();
      throw new HubAuthError();
    }
    const headers = new Headers(init?.headers);
    headers.set("Authorization", `Bearer ${token}`);
    const response = await fetch(`${baseUrl}${path}`, { ...init, headers });
    if (response.status === 401) {
      notifyHubAuthLost();
      throw new HubAuthError();
    }
    const text = await response.text();
    let body = null as ParsedBody;
    try {
      body = text ? JSON.parse(text) : null;
    } catch {
      body = null;
    }
    if (!response.ok) {
      const message = body && typeof body.message === "string" ? body.message : `The hub returned an error (${response.status}).`;
      throw new Error(message);
    }
    return body;
  }

  async function historyFor(part: WirePart, fromIso: string, signal?: AbortSignal) {
    const endpoint = part.kind === "sensor" ? "readings" : "state-history";
    const path = `/api/v1/parts/${encodeURIComponent(part.id)}/${endpoint}?from=${encodeURIComponent(fromIso)}&limit=2000`;
    try {
      const wire = (await request(path, { signal })) as WireHistory;
      return wire.points.map((point) => ({
        at: point.at,
        value: point.value,
        ...(part.kind === "actor" ? { source: point.source === "person" ? "person" : "system" } : {}),
      })) as HistoryPoint[];
    } catch (error) {
      if (error instanceof HubAuthError || signal?.aborted) throw error;
      return [] as HistoryPoint[];  // one part's history failing should not hide the rest of the page
    }
  }

  async function getSnapshot(signal?: AbortSignal) {
    const space = (await request("/api/v1/space", { signal })) as WireSpace;
    const generatedMs = Date.parse(space.generatedAt);
    clockOffsetMs = generatedMs - Date.now();
    const fromIso = new Date(generatedMs - HISTORY_MS).toISOString();
    const histories = await Promise.all(space.parts.map((part) => historyFor(part, fromIso, signal)));
    const buildNames: BuildNames = new Map(space.builds.map((build) => [build.id, build.name] as [string, string]));
    const snapshot: PartsSnapshot = {
      updatedAt: space.generatedAt,
      hub: { id: space.hub.hubId, name: space.hub.name, status: "online" },
      nodes: space.buds.map((bud) => toNode(bud, space.parts)),
      parts: space.parts.map((part, index) => toPart(part, buildNames, histories[index])),
      routines: space.builds.map((build) => ({ id: build.id, name: build.name, partIds: build.partIds })),
      notices: space.faults.map((fault) => fault.message),
    };
    return snapshot;
  }

  async function setControl(partId: string, metricId: string, value: ReadingValue) {
    if (metricId !== "power") throw new Error("This control is not available.");
    if (value !== "on" && value !== "off") throw new Error("Invalid control value.");

    const body = {
      state: value,
      ...(value === "on" ? { durationSeconds: MANUAL_RUN_SECONDS } : {}),
      expiresAt: new Date(Date.now() + clockOffsetMs + COMMAND_TTL_MS).toISOString(),
    };
    const created = (await request(`/api/v1/parts/${encodeURIComponent(partId)}/commands`, {
      method: "POST",
      headers: { "Content-Type": "application/json", "Idempotency-Key": randomKey() },
      body: JSON.stringify(body),
    })) as WireCommand;

    // The hub accepts a request before the bud confirms it. Wait briefly so problems show up on the page.
    const deadline = Date.now() + COMMAND_WAIT_MS;
    let command = created;
    while (command.status === "pending" && Date.now() < deadline) {
      await sleep(COMMAND_POLL_MS);
      command = (await request(`/api/v1/commands/${encodeURIComponent(created.id)}`)) as WireCommand;
    }
    if (command.status === "applied") return;
    if (command.status === "pending") throw new Error("The bud has not confirmed yet. Check the Parts page in a moment.");
    throw new Error(FAILURE_TEXT[command.reason ?? ""] ?? "The bud could not complete that request.");
  }

  return { getSnapshot, setControl };
}
