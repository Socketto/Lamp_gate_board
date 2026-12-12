import argparse
import os
from pathlib import Path
import subprocess
import sys
import venv


ESPTOOL_VERSION = "4.8.1"
FIRMWARE_NAME = "Gate.ino.bin"
APP_NAME = "GateEsp8266Updater"


def get_esptool_version(python_executable):
    try:
        result = subprocess.run(
            [
                str(python_executable),
                "-c",
                "import esptool; print(getattr(esptool, '__version__', ''))",
            ],
            capture_output=True,
            text=True,
        )
    except OSError:
        return ""
    if result.returncode != 0:
        return ""
    return result.stdout.strip()


def get_esptool_python():
    system_version = get_esptool_version(sys.executable)
    if system_version.startswith("4."):
        print("esptool {} trovato nel Python corrente.".format(system_version))
        return sys.executable

    local_app_data = os.environ.get("LOCALAPPDATA")
    if local_app_data:
        app_data = Path(local_app_data)
    else:
        app_data = Path.home() / "AppData" / "Local"

    environment = app_data / APP_NAME / "esptool-4"
    if os.name == "nt":
        environment_python = environment / "Scripts" / "python.exe"
    else:
        environment_python = environment / "bin" / "python"

    installed_version = get_esptool_version(environment_python)
    if installed_version.startswith("4."):
        print("esptool {} trovato nell'ambiente locale.".format(installed_version))
        return str(environment_python)

    print("esptool non trovato. Installazione automatica di esptool=={}...".format(ESPTOOL_VERSION))
    venv.EnvBuilder(with_pip=True).create(environment)
    subprocess.run(
        [
            str(environment_python),
            "-m",
            "pip",
            "install",
            "--disable-pip-version-check",
            "esptool=={}".format(ESPTOOL_VERSION),
        ],
        check=True,
    )

    installed_version = get_esptool_version(environment_python)
    if not installed_version.startswith("4."):
        raise RuntimeError("Installazione di esptool non riuscita.")
    return str(environment_python)


def list_serial_ports(python_executable):
    code = (
        "from serial.tools import list_ports; "
        "[print('{}\\t{}'.format(port.device, port.description)) "
        "for port in list_ports.comports()]"
    )
    result = subprocess.run(
        [str(python_executable), "-c", code],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        return []

    ports = []
    for line in result.stdout.splitlines():
        device, separator, description = line.partition("\t")
        if separator:
            ports.append((device.strip(), description.strip()))
    return ports


def choose_serial_port(python_executable, requested_port):
    if requested_port:
        return requested_port

    ports = list_serial_ports(python_executable)
    if not ports:
        return input("Nessuna porta rilevata. Inserisci la porta seriale (es. COM4): ").strip()

    if len(ports) == 1:
        device, description = ports[0]
        print("Porta rilevata: {} ({})".format(device, description))
        return device

    print("Porte seriali rilevate:")
    for index, (device, description) in enumerate(ports, start=1):
        print("  {}. {} ({})".format(index, device, description))

    selection = input("Seleziona il numero della porta o scrivi il nome (es. COM4): ").strip()
    if selection.isdigit():
        index = int(selection) - 1
        if 0 <= index < len(ports):
            return ports[index][0]
        raise ValueError("Numero porta non valido.")
    return selection


def parse_arguments():
    parser = argparse.ArgumentParser(
        description="Aggiorna via seriale una scheda ESP8266 con Gate.ino.bin."
    )
    parser.add_argument("--port", help="Porta seriale, per esempio COM4")
    parser.add_argument(
        "--firmware",
        type=Path,
        help="Percorso del firmware .bin; predefinito: {} accanto allo script".format(FIRMWARE_NAME),
    )
    parser.add_argument(
        "--baud",
        type=int,
        default=115200,
        help="Velocita seriale (predefinita: 115200)",
    )
    return parser.parse_args()


def main():
    args = parse_arguments()
    firmware = (args.firmware or (Path(__file__).resolve().parent / FIRMWARE_NAME)).resolve()
    if not firmware.is_file():
        raise FileNotFoundError(
            "Firmware non trovato: {}. Copia il file .bin accanto allo script.".format(firmware)
        )

    if sys.version_info < (3, 8):
        raise RuntimeError("E richiesto Python 3.8 o successivo.")

    python_executable = get_esptool_python()
    port = choose_serial_port(python_executable, args.port)
    if not port:
        raise ValueError("Porta seriale non specificata.")

    print("Firmware: {}".format(firmware))
    print("Scheda ESP8266 sulla porta {} a {} baud.".format(port, args.baud))
    print("La memoria flash della scheda verra sovrascritta.")
    if input("Avviare l'aggiornamento? [s/N]: ").strip().lower() not in ("s", "si", "y", "yes"):
        print("Aggiornamento annullato.")
        return 1

    command = [
        python_executable,
        "-m",
        "esptool",
        "--chip",
        "esp8266",
        "--port",
        port,
        "--baud",
        str(args.baud),
        "--before",
        "default_reset",
        "--after",
        "hard_reset",
        "write_flash",
        "--flash_mode",
        "keep",
        "--flash_size",
        "detect",
        "--verify",
        "0x0",
        str(firmware),
    ]
    result = subprocess.run(command)
    if result.returncode != 0:
        print("Aggiornamento non riuscito. Controlla porta, collegamento e modalita boot.")
        return result.returncode

    print("Aggiornamento completato e verificato.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError, ValueError) as error:
        print("Errore: {}".format(error), file=sys.stderr)
        sys.exit(1)