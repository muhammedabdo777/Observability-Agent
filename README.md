# obs-agent

> Lightweight C++17 log-forwarding and system-metrics agent for **QNX** and **Linux** targets.
> Collects logs and process metrics, forwards them to a self-contained **Loki + Grafana** Docker Compose stack.

---

## Dashboard

![Obs-Agent Grafana dashboard](docs/dashboard.png)

> Save a screenshot of `http://localhost:3000` as `docs/dashboard.png` to populate the image above.

![Obs-Agent panel](panel.png)

The dashboard provides **time-series graphs only** — no number panels:

| Panel | Metric | Color |
|-------|--------|-------|
| CPU Load % | System-wide CPU, threshold zones (green/yellow/red) | auto |
| RAM over time | Used (fill) + Total (dashed) | blue |
| Disk over time | Used (fill) + Total (dashed) | green |
| System Uptime | Seconds since last boot — a drop means reboot | purple |
| Process Memory (RSS) | One line per process — use the **Process** dropdown to filter | palette |
| Error & Warning rate | log/min for errors and warnings | red / yellow |
| Live log stream | Full log tail — use the **Search logs** box to filter | — |

**Dropdowns:**
- **Host** — select target device (defaults to All)
- **Process** — select All (default) or one/more process names to isolate their memory graph
- **Search logs** — free-text filter applied to the live log stream

---

## Architecture

### System architecture

```plantuml
@startuml
!include plantuml/system-architecture.puml
@enduml
```

> **Render locally:**
> ```bash
> java -jar plantuml.jar plantuml/system-architecture.puml
> # → plantuml/system-architecture.png
> ```
> Or paste the `.puml` file into [https://www.plantuml.com/plantuml/uml/](https://www.plantuml.com/plantuml/uml/)

```
┌─────────────────────────────────────┐        ┌──────────────────────────────┐
│  Target Device (QNX | Linux)        │        │  Docker Compose Stack        │
│                                     │        │                              │
│  ┌──────────────────────────────┐   │        │  ┌────────────────────────┐  │
│  │         AgentCore            │   │  HTTP  │  │    Loki  :3100         │  │
│  │  ┌──────────┐ ┌──────────┐  │   │──POST─▶│  │  log + metrics store   │  │
│  │  │LogReader │ │Metrics   │  │   │        │  └───────────┬────────────┘  │
│  │  │FileTail  │ │Collector │  │   │        │              │ LogQL         │
│  │  │Slog2(QNX)│ │/proc     │  │   │        │  ┌───────────▼────────────┐  │
│  │  └────┬─────┘ └────┬─────┘  │   │        │  │   Grafana  :3000       │  │
│  │       │            │        │   │        │  │  dashboards + explorer  │  │
│  │  ┌────▼────────────▼─────┐  │   │        │  └────────────────────────┘  │
│  │  │    LokiForwarder      │──┼───┘        └──────────────────────────────┘
│  │  │  batch · retry · HTTP │  │
│  │  └───────────────────────┘  │
│  └──────────────────────────────┘
└─────────────────────────────────────┘
```

### C++ component diagram

See [`plantuml/component-diagram.puml`](plantuml/component-diagram.puml) — shows internal C++ components, abstract interfaces (`LogReader`, `MetricsCollector`), and data-flow wiring through `AgentCore`.

### C++ class diagram

See [`plantuml/class-diagram.puml`](plantuml/class-diagram.puml) — full class hierarchy with members, platform-specific subclasses, and composition relationships.

### Runtime sequence flow

See [`plantuml/sequence-flow.puml`](plantuml/sequence-flow.puml) — startup sequence, steady-state log/metrics collection loop, flush cycle, and graceful shutdown.

---

## Project layout

```
obs-agent/
├── plantuml/                            # Architecture diagrams (PlantUML source)
│   ├── system-architecture.puml        #   Deployment / system overview
│   ├── component-diagram.puml          #   C++ component & interface diagram
│   ├── class-diagram.puml              #   Full C++ class hierarchy
│   └── sequence-flow.puml              #   Startup, data flow, shutdown
│
├── agent/                              # C++17 agent (runs on target)
│   ├── CMakeLists.txt
│   ├── cmake/
│   │   └── qnx_toolchain.cmake         # QNX SDP cross-compile toolchain
│   ├── config.json                     # Agent configuration
│   ├── include/
│   │   ├── Config.hpp                  # Config structs + JSON loader
│   │   ├── Logger.hpp                  # Thread-safe structured console logger
│   │   ├── LogReader.hpp               # Abstract log reader interface
│   │   ├── MetricsCollector.hpp        # Abstract metrics collector interface
│   │   ├── LokiForwarder.hpp           # Batching HTTP forwarder
│   │   └── AgentCore.hpp               # Top-level orchestrator
│   └── src/
│       ├── main.cpp
│       ├── Config.cpp
│       ├── LogReader.cpp               # FileTailReader + QNX Slog2Reader
│       ├── MetricsCollector.cpp        # LinuxMetricsCollector + QnxMetricsCollector
│       ├── LokiForwarder.cpp
│       └── AgentCore.cpp
│
└── docker/                             # Docker Compose stack (dev/ops machine)
    ├── docker-compose.yml
    ├── loki/
    │   └── loki-config.yaml
    └── grafana/
        └── provisioning/
            ├── datasources/
            │   └── loki.yaml           # Auto-wires Loki datasource
            └── dashboards/
                ├── provider.yaml
                └── obs-agent.json      # Pre-built dashboard (auto-loaded)
```

---

## Quick start

### 1 — Start the Docker stack

```bash
cd docker
docker compose up -d
```

| Service  | URL                       | Notes                       |
|----------|---------------------------|-----------------------------|
| Grafana  | http://localhost:3000     | Anonymous admin — no login  |
| Loki     | http://localhost:3100     | No auth required            |

The Loki datasource and the **Obs-Agent — System & Log Monitor** dashboard are provisioned automatically on first start.

### 2 — Configure the agent

Edit `agent/config.json`:

```json
{
  "loki": {
    "host": "192.168.1.100",
    "port": 3100
  },
  "labels": {
    "host": "my-target",
    "env":  "dev"
  },
  "sources": [
    { "type": "syslog", "path": "/var/log/syslog",   "appLabel": "system" },
    { "type": "file",   "path": "/var/log/myapp.log", "appLabel": "myapp"  }
  ],
  "metrics": {
    "enabled":    true,
    "intervalMs": 5000
  }
}
```

> Set `"host"` to the IP of the machine running Docker.

### 3 — Build for Linux

```bash
cd agent
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/obs-agent config.json
```

### 4 — Cross-compile for QNX

Requires QNX SDP installed. Export the SDP paths then build:

```bash
export QNX_HOST=/opt/qnx800/host/linux/x86_64
export QNX_TARGET=/opt/qnx800/target/qnx

cd agent
cmake -B build-qnx \
      -DCMAKE_TOOLCHAIN_FILE=cmake/qnx_toolchain.cmake \
      -DCMAKE_BUILD_TYPE=Release
cmake --build build-qnx -j$(nproc)

scp build-qnx/obs-agent user@qnx-target:/usr/local/bin/
scp config.json          user@qnx-target:/etc/obs-agent/config.json

ssh user@qnx-target obs-agent /etc/obs-agent/config.json
```

---

## Grafana dashboard

Open `http://localhost:3000` — the **Obs-Agent — System & Log Monitor** dashboard loads automatically.

### Dashboard sections

| Row | Panel | Unit | Notes |
|-----|-------|------|-------|
| **System Health** | CPU Load % | % | Full-width, time series, orange fill |
| **System Health** | RAM | kB | Used (blue fill) + Total (dashed) |
| **System Health** | Disk | kB | Used (green fill) + Total (dashed) |
| **System Health** | Uptime | seconds | Small strip — a drop signals a reboot |
| **Process Monitor** | Process CPU % | % | One line per process; 100 % = 1 full core |
| **Process Monitor** | Process RAM (RSS) | kB | Resident memory per process |
| **Logs** | Error & Warning rate | events/min | Red = errors, yellow = warnings |
| **Logs** | Live log stream | — | Scrolling tail; filtered by Search box |

All panels are **time-series graphs** — no stat or gauge panels.

### Filters (top of dashboard)

| Variable      | Type     | Default | Description                                         |
|---------------|----------|---------|-----------------------------------------------------|
| **Host**      | dropdown | All     | Filter by target hostname (`labels.host` in config) |
| **Process**   | dropdown | All     | Multi-select — isolate specific process lines       |
| **Search logs** | text   | (empty) | Free-text filter applied to the live log stream     |

---

## Configuration reference

| Key                        | Type            | Default                   | Description                              |
|----------------------------|-----------------|---------------------------|------------------------------------------|
| `loki.host`                | string          | `"localhost"`             | Loki server hostname or IP               |
| `loki.port`                | int             | `3100`                    | Loki HTTP port                           |
| `loki.pushPath`            | string          | `"/loki/api/v1/push"`     | Loki push endpoint path                  |
| `loki.timeoutMs`           | int             | `5000`                    | HTTP request timeout (ms)                |
| `loki.batchSize`           | int             | `30`                      | Max entries per HTTP push                |
| `loki.flushIntervalMs`     | int             | `2000`                    | How often the flush thread runs (ms)     |
| `labels.host`              | string          | `""`                      | Host label attached to all Loki streams  |
| `labels.env`               | string          | `""`                      | Environment label (`dev`, `prod`, …)     |
| `labels.platform`          | string          | auto-detected             | `"linux"` or `"qnx"` — set automatically|
| `sources[].type`           | string          | —                         | `"file"`, `"syslog"`, or `"slog2"`       |
| `sources[].path`           | string          | —                         | Filesystem path to tail                  |
| `sources[].appLabel`       | string          | —                         | Value of the `{app}` Loki label          |
| `metrics.enabled`          | bool            | `true`                    | Enable metrics collection                |
| `metrics.intervalMs`       | int             | `5000`                    | Collection interval (ms)                 |
| `metrics.collectCpu`       | bool            | `true`                    | Collect system-wide CPU usage            |
| `metrics.collectMemory`    | bool            | `true`                    | Collect total / available / used memory  |
| `metrics.collectDisk`      | bool            | `true`                    | Collect root filesystem disk usage       |
| `metrics.collectProcesses` | bool            | `true`                    | Collect per-process RSS and state        |
| `processFilter`            | array of string | `[]` — collect all        | Optional allowlist of process names. **Empty (default):** full visibility, higher Loki volume on busy targets. **Non-empty:** lower ingestion/storage, but unlisted processes are invisible. Grafana filters either way. |

---

## Rendering PlantUML diagrams locally

```bash
# Download the PlantUML JAR (requires Java 8+)
curl -L -o plantuml.jar \
  https://github.com/plantuml/plantuml/releases/latest/download/plantuml.jar

# Render all diagrams to PNG
java -jar plantuml.jar plantuml/*.puml

# Render to SVG
java -jar plantuml.jar -tsvg plantuml/*.puml
```

Output files appear alongside each `.puml` source file.

Alternatively, use the [VS Code PlantUML extension](https://marketplace.visualstudio.com/items?itemName=jebbs.plantuml) for live preview, or paste any `.puml` file into [plantuml.com/plantuml](https://www.plantuml.com/plantuml/uml/).

---

## Dependencies

All dependencies are fetched automatically by CMake `FetchContent` — no system installs required on the target.

| Library           | Version  | Licence | Purpose                          |
|-------------------|----------|---------|----------------------------------|
| nlohmann/json     | 3.11.3   | MIT     | JSON config parsing              |
| cpp-httplib       | 0.15.3   | MIT     | HTTP client for Loki push API    |

---

## Licence

MIT — see [LICENSE](LICENSE)
