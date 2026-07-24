# DuckyClaw / DuckyHome

DuckyHome is a TuyaOpen-based edge AI and smart-home application. It combines voice interaction, instant-messaging channels, a device-side agent loop, local tools, environmental sensing, display UI, and hardware interaction in one firmware project.

The main application is `DuckyHome/`. In a TuyaOpen development tree, place it at:

```text
TuyaOpen/apps/tuya.ai/DuckyHome
```

## Repository layout

```text
.
|-- DuckyHome/       # Main firmware application
|-- DuckyClaw/       # Reusable agent, IM, tools, memory, and gateway modules
`-- your_chat_bot/   # Upstream/reference TuyaOpen voice-chat application
```

### DuckyHome

`DuckyHome/` is the main hardware application and contains:

```text
DuckyHome/
|-- config/          # Board-specific configuration presets
|-- docs/            # Hardware and interaction documentation
|-- include/         # Application configuration and public headers
|-- src/
|   |-- battery/     # Battery monitoring
|   |-- core/        # Main application logic
|   |-- display/     # Simple, LVGL, and custom display implementations
|   |-- duckyclaw/   # Embedded agent loop, context, tools, and voice bridge
|   `-- hal/         # Sensors, gesture, LCD, and servo drivers
|-- CMakeLists.txt   # Build source and dependency configuration
|-- Kconfig          # Feature switches
`-- build.bat        # Windows build helper
```

Major optional capabilities include:

- Voice wake-up and conversational interaction
- Feishu, Telegram, Discord, Weixin, and QQ messaging channels
- Device-side tools, persistent memory, scheduled tasks, and file access
- Local or UDP smart-home device control
- SHT31 temperature/humidity sensing and weather information
- LCD interface, emotion display, gesture input, and servo-ear interaction

### DuckyClaw

`DuckyClaw/` provides the reusable modules used by the main application:

- Agent loop and context construction
- IM message bus and channel adapters
- Smart-home, sensor, weather, cron, file, and execution tools
- Memory and session management
- WebSocket/ACP gateway support
- TuyaOpen SDK submodule and board configurations

The DuckyHome build references several modules from the surrounding `DuckyClaw` project, so keep the directory relationship described in the setup section.

### your_chat_bot

`your_chat_bot/` is retained as a reference implementation of the TuyaOpen voice-chat application. It is not the primary DuckyHome application.

## Setup

Clone the repository and initialize the TuyaOpen submodule:

```bash
git clone https://github.com/Labubu-cm/Duckyclaw.git
cd Duckyclaw/DuckyClaw
git submodule update --init --recursive
```

Copy the main application into the TuyaOpen application directory:

```bash
mkdir -p TuyaOpen/apps/tuya.ai/DuckyHome
cp -a ../DuckyHome/. TuyaOpen/apps/tuya.ai/DuckyHome/
```

On PowerShell:

```powershell
New-Item -ItemType Directory -Force .\TuyaOpen\apps\tuya.ai\DuckyHome | Out-Null
Copy-Item -Recurse -Force ..\DuckyHome\* .\TuyaOpen\apps\tuya.ai\DuckyHome\
```

Select a board preset and create the local configuration:

```bash
cd TuyaOpen/apps/tuya.ai/DuckyHome
cp config/TUYA_T5AI_CORE.config app_default.config
```

Other supported board presets are available in `DuckyHome/config/`.

## Credentials

Credentials are intentionally excluded from the repository.

Copy the template:

```bash
cp include/tuya_app_config_secrets.h.example include/tuya_app_config_secrets.h
```

Then configure:

- Tuya product ID, device UUID, and authorization key
- The selected IM channel credentials
- Optional gateway address and token

Do not commit `include/tuya_app_config_secrets.h` or `app_default.config`.

## Build

Initialize the TuyaOpen environment from the SDK root, then build from the DuckyHome directory:

```bash
cd DuckyClaw/TuyaOpen
. ./export.sh
cd apps/tuya.ai/DuckyHome
python ../../../tos.py build
```

On Windows, run `DuckyClaw/TuyaOpen/export.bat` once and then execute:

```text
DuckyClaw/TuyaOpen/apps/tuya.ai/DuckyHome/build.bat
```

Build outputs are generated locally and are not included in the repository.

## License

See the license files in the corresponding project and TuyaOpen directories.
