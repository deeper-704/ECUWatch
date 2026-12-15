import { useEffect, useState } from "react";
import { createRoot } from "react-dom/client";
import "./style.css";

type Unit = {
  id: string;
  pid: number;
  status: string;
  fault: string;
  period_ms: number;
  sequence: number;
  samples: number;
  age_ms: number | null;
  arrival_ms: number;
  rtt_ms: number;
  misses: number;
  gaps: number;
  latency: number[];
  signals: {
    label: string;
    unit: string;
    value: number | null;
    min: number;
    max: number;
  }[];
};
type Log = {
  id: number;
  timestamp: number;
  uptime_ms: number;
  ecu: string;
  level: string;
  message: string;
};
type Trial = {
  ecu: string;
  action: string;
  detection_ms: number | null;
  recovery_ms: number | null;
  reset: boolean;
  complete: boolean;
};
type Snapshot = {
  platform: string;
  transport: string;
  uptime_ms: number;
  ecus: Unit[];
  events: Log[];
  reports: Trial[];
};
const titles: Record<string, string> = {
  overview: "System overview",
  trials: "Fault trials",
  events: "Event history",
};
const faults: Record<string, string> = {
  crash: "Process crash",
  delay: "Timing delay",
  anomaly: "Sensor anomaly",
  loss: "Message loss",
  freeze: "Process freeze",
};
const paths: Record<string, string> = {
  wave: "M2 13h4l3-8 4 14 4-12 2 6h3",
  overview: "M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z",
  trials: "M9 3h6 M10 3v6L4 19q-.7 2 2 2h12q2.5 0 1.5-2L14 9V3 M8 15h8",
  events: "M5 3h14v18H5z M8 8h8 M8 12h8 M8 16h5",
  chip: "M6 6h12v12H6z M9 2v4m6-4v4M9 18v4m6-4v4M2 9h4m-4 6h4m12-6h4m-4 6h4",
  alert: "m12 3 10 17H2z M12 9v5m0 2v1",
  clock: "M12 3a9 9 0 1 0 .1 0 M12 6v6l4 2",
  pulse: "M2 14h4l3-9 4 15 4-11 2 5h3",
  engine: "M3 9h3l3-3h7l3 3h2v8h-4l-2 2H8l-3-4H3z M8 3h7 M1 9v7",
  brake: "M12 4a8 8 0 1 0 7 11 M12 8a4 4 0 1 0 .1 0 M14 2l6 3 2 6-4 1-2-5-4-1z",
  battery: "M2 7h18v11H2z M20 10h2v5h-2 M5 12h4m-2-2v4m5-2h4",
  steering:
    "M12 3a9 9 0 1 0 .1 0 M4 10l6 2 1 8m9-10-6 2-1 8 M10 11l2-2 2 2-2 3z",
  network: "M3 3h6v5H3z M15 16h6v5h-6z M3 16h6v5H3z M6 8v8 M6 12h12v4",
  play: "m7 4 13 8-13 8z",
  reset: "M3 10a9 9 0 1 1 1 7 M3 4v6h6",
  down: "M12 3v12m-5-5 5 5 5-5 M4 16v5h16v-5",
  arrow: "M5 12h14m-6-6 6 6-6 6",
};
function Icon({ name, size = 18 }: { name: string; size?: number }) {
  return (
    <svg
      aria-hidden="true"
      width={size}
      height={size}
      viewBox="0 0 24 24"
      fill="none"
      stroke="currentColor"
      strokeWidth="1.65"
      strokeLinecap="round"
      strokeLinejoin="round"
    >
      <path d={paths[name]} />
    </svg>
  );
}
const cap = (s: string) => s.charAt(0).toUpperCase() + s.slice(1);
const num = (n: number | null, d = 2) => (n == null ? "—" : n.toFixed(d));
const elapsed = (ms: number) => new Date(ms).toISOString().slice(11, 19);
function useTelemetry() {
  const [data, setData] = useState<Snapshot | null>(null),
    [live, setLive] = useState(false);
  useEffect(() => {
    let stopped = false,
      sock: WebSocket,
      timer: ReturnType<typeof setTimeout>;
    const connect = () => {
      sock = new WebSocket(
        `${location.protocol === "https:" ? "wss" : "ws"}://${location.host}/ws/telemetry`,
      );
      sock.onmessage = (e) => {
        if (stopped) return;
        const s = JSON.parse(e.data);
        if (s.error) {
          setLive(false);
          return;
        }
        setData(s);
        setLive(true);
      };
      sock.onclose = () => {
        if (!stopped) {
          setLive(false);
          timer = setTimeout(connect, 1000);
        }
      };
    };
    connect();
    return () => {
      stopped = true;
      clearTimeout(timer);
      sock.close();
    };
  }, []);
  return { data, live };
}
function Trace({
  values,
  large = false,
}: {
  values: number[];
  large?: boolean;
}) {
  const w = large ? 690 : 145,
    h = large ? 146 : 28;
  const window = values.slice(large ? -120 : -36);
  const max = Math.max(0.01, ...window) * 1.15;
  const points = window
    .map(
      (v, i) =>
        `${((i * w) / Math.max(1, window.length - 1)).toFixed(2)},${(h - 3 - ((h - 6) * v) / max).toFixed(2)}`,
    )
    .join(" ");
  return (
    <div className={large ? "scope" : "spark"}>
      {large && (
        <div className="yaxis">
          <span>{num(max, 3)}</span>
          <span>{num(max / 2, 3)}</span>
          <span>0 ms</span>
        </div>
      )}
      <svg
        role="img"
        aria-label="Recent measured IPC round-trip times"
        viewBox={`0 0 ${w} ${h}`}
        preserveAspectRatio="none"
      >
        {window.length > 0 && (
          <>
            <polygon
              points={`0,${h} ${points} ${w},${h}`}
              fill="currentColor"
              opacity=".08"
            />
            <polyline
              points={points}
              fill="none"
              stroke="currentColor"
              vectorEffect="non-scaling-stroke"
              strokeWidth={large ? 1.8 : 1.25}
            />
          </>
        )}
      </svg>
    </div>
  );
}
function Metric({
  icon,
  label,
  value,
  foot,
}: {
  icon: string;
  label: string;
  value: string;
  foot: string;
}) {
  return (
    <div className="metric">
      <div className="metric-label">
        <Icon name={icon} size={16} />
        {label}
      </div>
      <strong>{value}</strong>
      <small>{foot}</small>
    </div>
  );
}
function Logs({ rows }: { rows: Log[] }) {
  return (
    <div className="table-scroll">
      <table>
        <thead>
          <tr>
            <th>Time</th>
            <th>Level</th>
            <th>Source</th>
            <th>Diagnostic event</th>
          </tr>
        </thead>
        <tbody>
          {rows.map((e) => (
            <tr key={e.id}>
              <td className="mono">
                {new Date(e.timestamp).toLocaleTimeString("en-GB", {
                  hour12: false,
                })}
              </td>
              <td>
                <span className={"tag " + e.level.toLowerCase()}>
                  {e.level}
                </span>
              </td>
              <td>{cap(e.ecu)}</td>
              <td>{e.message}</td>
            </tr>
          ))}
        </tbody>
      </table>
      {!rows.length && <div className="empty">No matching events.</div>}
    </div>
  );
}
function Trials({ rows }: { rows: Trial[] }) {
  return (
    <div className="table-scroll">
      <table>
        <thead>
          <tr>
            {["Target", "Fault", "Detection", "Recovery", "Trial status"].map(
              (x) => (
                <th key={x}>{x}</th>
              ),
            )}
          </tr>
        </thead>
        <tbody>
          {rows.map((r, i) => (
            <tr key={i}>
              <td>{cap(r.ecu)}</td>
              <td>{faults[r.action]}</td>
              <td>{num(r.detection_ms)} ms</td>
              <td>{num(r.recovery_ms)} ms</td>
              <td>
                {r.complete
                  ? "Recovered"
                  : r.reset
                    ? "Recovering"
                    : r.detection_ms != null
                      ? "Detected"
                      : "Observing"}
              </td>
            </tr>
          ))}
        </tbody>
      </table>
      {!rows.length && (
        <div className="empty">
          Inject a fault to record a detection and recovery trial.
        </div>
      )}
    </div>
  );
}
function download(data: Snapshot) {
  const url = URL.createObjectURL(
    new Blob([JSON.stringify(data, null, 2)], { type: "application/json" }),
  );
  const a = document.createElement("a");
  a.href = url;
  a.download = "ecuwatch-session.json";
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
function App() {
  const { data, live } = useTelemetry();
  const [page, setPage] = useState("overview"),
    [selected, select] = useState("engine"),
    [fault, choose] = useState("crash");
  const [busy, setBusy] = useState(false),
    [notice, notify] = useState(""),
    [filter, setFilter] = useState("All levels");
  const ecus = data?.ecus || [],
    unit = ecus.find((u) => u.id === selected),
    reports = data?.reports || [],
    active = reports.find((r) => r.ecu === selected && !r.complete);
  const online = ecus.filter(
    (u) => u.pid > 0 && u.age_ms != null && u.age_ms < 3 * u.period_ms,
  ).length;
  const faultsNow = ecus.filter((u) => u.fault).length,
    delays = ecus
      .filter((u) => u.latency.length && u.status === "Healthy")
      .map((u) => u.rtt_ms);
  const logs = [...(data?.events || [])].reverse();
  async function command(reset: boolean) {
    setBusy(true);
    notify("");
    try {
      const res = await fetch("/api/faults/" + (reset ? "reset" : "inject"), {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(
          reset ? { ecu: selected } : { ecu: selected, fault },
        ),
      });
      const json = await res.json();
      if (!res.ok) throw Error(json.detail || "Command failed");
      notify(
        reset
          ? "Recovery requested."
          : `${faults[fault]} requested for ${cap(selected)}.`,
      );
    } catch (e) {
      notify(e instanceof Error ? e.message : "Monitor unavailable");
    } finally {
      setBusy(false);
    }
  }
  const pick = (id: string) => {
    select(id);
    notify("");
  };
  const nav = (id: string) => {
    setPage(id);
    window.scrollTo(0, 0);
  };
  return (
    <div className="app">
      <aside>
        <div className="brand">
          <span className="brand-icon">
            <Icon name="wave" size={27} />
          </span>
          ECU<span>Watch</span>
        </div>
        <div className="nav-label">Workspace</div>
        <nav>
          {Object.keys(titles).map((k) => (
            <button
              key={k}
              aria-current={page === k ? "page" : undefined}
              className={k === page ? "current" : ""}
              onClick={() => nav(k)}
            >
              <Icon name={k} />
              {titles[k]}
            </button>
          ))}
        </nav>
        <div className="runtime">
          <Icon name="network" />
          <div>
            <small>Monitor runtime</small>
            <b>{data?.platform || "Awaiting monitor"}</b>
          </div>
        </div>
      </aside>
      <main>
        <header>
          <div className="crumb">
            Workspace <span>/</span> <b>{titles[page]}</b>
          </div>
          <span className={"connection " + (live ? "on" : "off")}>
            <i />
            {live ? "Connected" : "Disconnected"}
          </span>
        </header>
        <div className="content">
          <div className="intro">
            <div>
              <div className="eyebrow">
                <span /> Diagnostics console
              </div>
              <h1>{titles[page]}</h1>
            </div>
            <button
              className="secondary"
              onClick={() => data && download(data)}
              disabled={!data}
            >
              <Icon name="down" size={15} />
              Export session
            </button>
          </div>
          {!live && (
            <p role="status" className="warning">
              {data
                ? "Connection lost. Showing the last received snapshot."
                : "Waiting for the ECU monitor to connect."}
            </p>
          )}
          {page === "overview" && (
            <>
              <section className="metrics">
                <Metric
                  icon="chip"
                  label="Online ECUs"
                  value={data ? `${online} / ${ecus.length}` : "—"}
                  foot="Reporting heartbeats"
                />
                <Metric
                  icon="alert"
                  label="Active faults"
                  value={data ? String(faultsNow) : "—"}
                  foot="ECUs with an open fault"
                />
                <Metric
                  icon="pulse"
                  label="Mean IPC latency"
                  value={
                    delays.length
                      ? num(
                          delays.reduce((a, b) => a + b, 0) / delays.length,
                          3,
                        ) + " ms"
                      : "—"
                  }
                  foot="Healthy ECU round trips"
                />
                <Metric
                  icon="clock"
                  label="Monitor uptime"
                  value={data ? elapsed(data.uptime_ms) : "—"}
                  foot={data?.transport || "Awaiting telemetry"}
                />
              </section>
              <div className="section-title">
                <h2>ECU health</h2>
                <small>Select a unit to inspect</small>
              </div>
              <div className="units">
                {ecus.map((u) => (
                  <button
                    className={"unit " + (selected === u.id ? "selected" : "")}
                    aria-pressed={selected === u.id}
                    key={u.id}
                    onClick={() => pick(u.id)}
                  >
                    <div className="unit-top">
                      <span className="device">
                        <Icon name={u.id} size={21} />
                      </span>
                      <span className={"status " + u.status.toLowerCase()}>
                        <i />
                        {u.status}
                      </span>
                    </div>
                    <h3>{cap(u.id)} ECU</h3>
                    <div className="unit-read">
                      <span>{u.period_ms} ms period</span>
                      <Trace values={u.latency} />
                    </div>
                  </button>
                ))}
              </div>
              <section className="panels">
                <article className="panel telemetry">
                  <div className="panel-heading">
                    <div className="heading">
                      <Icon name="wave" />
                      <h2>Live telemetry</h2>
                    </div>
                    <span className="pill">{cap(selected)} ECU</span>
                  </div>
                  <div className="chart-head">
                    <span className="muted">IPC round-trip time</span>
                    <strong>
                      {unit?.latency.length ? num(unit.rtt_ms, 3) : "—"}{" "}
                      <small>ms</small>
                    </strong>
                  </div>
                  <Trace large values={unit?.latency || []} />
                  <div className="xaxis">
                    <span>
                      Last {Math.min(120, unit?.latency.length || 0)} samples
                    </span>
                    <span>Latest</span>
                  </div>
                  <div className="signals">
                    {unit?.signals.map((s) => (
                      <div key={s.label}>
                        <small>{s.label}</small>
                        <b
                          className={
                            s.value != null &&
                            (s.value > s.max || s.value < s.min)
                              ? "out"
                              : ""
                          }
                        >
                          {num(s.value, 1)} <em>{s.unit}</em>
                        </b>
                      </div>
                    ))}
                  </div>
                  <details>
                    <summary>Process and timing details</summary>
                    <dl>
                      {Object.entries({
                        "Process ID": unit?.pid || "Offline",
                        "Last sequence": unit?.sequence,
                        "Inter-arrival": num(unit?.arrival_ms ?? null) + " ms",
                        "Missed deadlines": unit?.misses,
                        "Missing messages": unit?.gaps,
                        "Current fault": unit?.fault || "None",
                      }).map(([k, v]) => (
                        <div key={k}>
                          <dt>{k}</dt>
                          <dd>{v}</dd>
                        </div>
                      ))}
                    </dl>
                  </details>
                </article>
                <article className="panel lab">
                  <div className="panel-heading">
                    <div className="heading">
                      <Icon name="trials" />
                      <h2>Fault injection lab</h2>
                    </div>
                  </div>
                  <div className="lab-body">
                    <label>
                      Target ECU
                      <select
                        value={selected}
                        onChange={(e) => pick(e.target.value)}
                      >
                        {["engine", "brake", "battery", "steering"].map((x) => (
                          <option key={x} value={x}>
                            {cap(x)} ECU
                          </option>
                        ))}
                      </select>
                    </label>
                    <label>
                      Fault scenario
                      <select
                        value={fault}
                        onChange={(e) => {
                          choose(e.target.value);
                          notify("");
                        }}
                      >
                        {Object.entries(faults).map(([k, v]) => (
                          <option key={k} value={k}>
                            {v}
                          </option>
                        ))}
                      </select>
                    </label>
                    <button
                      className="primary"
                      disabled={
                        busy || !live || !!active || unit?.status !== "Healthy"
                      }
                      onClick={() => command(false)}
                    >
                      <Icon name="play" size={15} />
                      Inject fault
                    </button>
                    <button
                      className="secondary full"
                      disabled={
                        busy ||
                        !live ||
                        (!active && unit?.status === "Healthy") ||
                        !!active?.reset
                      }
                      onClick={() => command(true)}
                    >
                      <Icon name="reset" size={15} />
                      Recover ECU
                    </button>
                    <p role="status" className="feedback">
                      {active?.detection_ms != null
                        ? `${faults[active.action]} detected in ${num(active.detection_ms)} ms.`
                        : notice}
                    </p>
                  </div>
                </article>
              </section>
              <article className="panel">
                <div className="panel-heading">
                  <div className="heading">
                    <Icon name="events" />
                    <h2>Diagnostic events</h2>
                  </div>
                  <button className="text-btn" onClick={() => nav("events")}>
                    View history <Icon name="arrow" size={14} />
                  </button>
                </div>
                <Logs rows={logs.slice(0, 5)} />
              </article>
            </>
          )}
          {page === "trials" && (
            <article className="panel">
              <div className="panel-heading">
                <h2>Detection and recovery measurements</h2>
                <span className="pill">{reports.length} trials</span>
              </div>
              <Trials rows={[...reports].reverse()} />
            </article>
          )}
          {page === "events" && (
            <article className="panel">
              <div className="panel-heading">
                <h2>Diagnostic events</h2>
                <select
                  aria-label="Filter events by level"
                  value={filter}
                  onChange={(e) => setFilter(e.target.value)}
                >
                  {["All levels", "INFO", "COMMAND", "FAULT", "WARN"].map(
                    (x) => (
                      <option key={x}>{x}</option>
                    ),
                  )}
                </select>
              </div>
              <Logs
                rows={logs.filter(
                  (e) => filter === "All levels" || e.level === filter,
                )}
              />
            </article>
          )}
        </div>
      </main>
    </div>
  );
}
createRoot(document.getElementById("root")!).render(<App />);
