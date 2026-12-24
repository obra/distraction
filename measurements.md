# What fits on the Metalio Plus?

Measured 2026-12-22 UTC. These are build and host-test results. No image was installed, no USB session was opened, and no live Hub, tailnet or speech account participated.

## A smaller starting point

I built CloudZao's standalone 4.7-inch starter on macOS for the ESP32-S31. Then I linked the network and audio libraries it would need. The largest probe **adds 136,768 bytes of image and 7,344 bytes of static internal memory for MicroLink** compared with the same build without its entry points. A 5 MiB slot would have 1,981,584 bytes left. That is enough reason to prototype. It does not establish the fit of the final client.

| S31 image | App bytes | Static DIRAM bytes | What the linker retained |
| --- | ---: | ---: | --- |
| Generated starter with Wi-Fi option | 2,264,400 | 138,616 | Panel, touch, fonts, power, storage and demo. The unused Wi-Fi backend was stripped. |
| Wi-Fi | 2,922,016 | 189,598 | Starter plus network configuration, scan and connection functions |
| Transport | 3,124,528 | 192,356 | Wi-Fi, I²S driver, WebSocket, TLS and certificate bundle |
| Tunnel | **3,261,296** | **199,700** | Transport plus stock MicroLink 2.3.0 including control and relay support |

The transport and tunnel rows share the same configured build and differ only in retained symbols. The first two rows use the starter's default component set. Image sizes include segment alignment, so differences are specific to these links. DIRAM is the linker's combined internal instruction/data region. Only a running device can report the free heap after startup.

The probe still runs the vendor's demonstration entry point. Retaining functions measures the cost of linking their dependencies. It does not call those functions. Excluded work includes the Evener UI and wire client, the Bluetooth audio chip handshake, actual microphone capture, transcription logic, QR decoder, camera, credential protection, and the final storage/update design. All runtime allocations, including handshakes and task stacks, require separate measurement.

## How to reproduce the comparison

1. Use [CloudZao 8c3359f](https://github.com/CloudZao/Metalio-E-INK4-Plus/tree/8c3359f45a3ce88080d84ea584dce69afa112ff4/tools/firmware-pocket-skill/metalio-plus-firmware) and [ESP-IDF v6.1](https://github.com/espressif/esp-idf/tree/fff9895c82d744c7237be8847347bdd1b07c6643). The cached SDK reports `v6.1-dirty` because of a local CMake change escaping quotes in exported build properties. The only tracked SDK difference was in `tools/cmake/build.cmake`. Tools were Python 3.12.13, riscv32-esp-elf GCC 15.2.0 (esp-15.2.0_20251204), CMake 4.4.3, Ninja 1.13.2, esp-idf-size 2.3.2 and esptool 5.7.0.
2. From the vendor package root, generate separate temporary starter directories with `python -B skills/firmware-build/scripts/create_plus_project.py --output <new-directory> --app-id plus_probe --name 'Plus Probe' --wifi`. Leave the default storage mode, font and posters. The starter's Wi-Fi configuration depends on a card and its demo does not implement Wi-Fi setup.
3. For the transport and tunnel comparison only, put the [MicroLink 2.3.0](https://components.espressif.com/components/camm2325/microlink/versions/2.3.0/readme) and [cJSON 1.7.19~2](https://components.espressif.com/components/espressif/cjson/versions/1.7.19~2/readme) components under `components/camm2325__microlink` and `components/espressif__cjson`. I used the cached registry sources without the CPYOS memory patch. Set the generated project's component list to `main tcp_transport camm2325__microlink`. Set `CONFIG_LWIP_MAX_SOCKETS=16` and enable `CONFIG_ML_CTRL_TLS`, `CONFIG_ML_CTRL_TLS_VERIFY_CERT` and `CONFIG_ML_DERP_VERIFY_CERT` in the defaults. The resulting config retained 16 peers and internal mbedTLS allocation. Insecure ESP-TLS was off.
4. With the SDK active, set `IDF_COMPONENT_MANAGER=0` for these local inputs. Run `cmake -S . -B build -G Ninja -DIDF_TARGET=esp32s31 -DPYTHON="$IDF_PYTHON_ENV_PATH/bin/python"` and `cmake --build build --parallel 4`. Preserve the original ELF, map and binary. For each measurement, replay the final C++ link from `ninja -t commands plus_probe.elf` in the build directory with distinct map and ELF outputs. Add one `-Wl,-u,<symbol>` argument per retained symbol. Keep all existing linker scripts, libraries, object paths and section garbage collection. Replay the matching esptool elf2image command for each new ELF. The CMake cache flag alone did not reach this SDK's link command.
5. Verify inclusion with `riscv32-esp-elf-nm --defined-only`, measure the actual binary length and read the DIRAM row from `python -m esp_idf_size <image>.map --format csv`. Validate with `esptool --chip esp32s31 image-info <image>.bin`. Both comparison images defined all requested symbols (45 and 53). The image checksums and validation hashes passed. Timestamps and paths can change hashes on rebuild.

The retained names below are cumulative. For the Wi-Fi group, take the 22 global text symbols in `esp-idf/main/libmain.a` with C++ names in the `pocket` namespace containing `Wifi`, using their mangled names. For the remaining groups, expand each suffix with the indicated prefix.

| Group | Prefix | Suffixes |
| --- | --- | --- |
| Transport | `i2s_` | new_channel, channel_init_std_mode, channel_enable, channel_read, channel_disable, del_channel |
| Transport | `esp_transport_ws_` | init, set_config, send_raw, get_upgrade_request_status, get_read_payload_len, get_read_opcode, get_fin_flag |
| Transport | `esp_transport_ssl_` | init, crt_bundle_attach, set_interface_name |
| Transport | `esp_transport_` | tcp_init, connect, close, read, write, destroy |
| Transport | `esp_` | crt_bundle_attach |
| Tunnel | `microlink_` | init, start, stop, destroy, get_auth_url, get_state, get_vpn_ip, default_device_name |

These probes are research outputs, unsuitable for installation.

## What the existing reader builds tell us

I checked lengths and decoded the compiled partition tables of the two earlier images. They are historical points of comparison. Upstream CrossPoint has advanced since this local build.

| Local checkout and revision | App bytes | Bytes per app slot | Spare bytes |
| --- | ---: | ---: | ---: |
| crosspoint-reader-plus at `d5bdf87`, unmodified reader | 6,460,944 | 6,553,600 | 92,656 |
| CPYOS with Evener and QR viewfinder | 6,405,056 | 6,684,672 | 279,616 |

The [vendor table](https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/partitions/16m.csv) has two 5 MiB slots. The generated standalone starter instead has one 13 MiB factory slot. The [starter layout](https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/8c3359f45a3ce88080d84ea584dce69afa112ff4/tools/firmware-pocket-skill/metalio-plus-firmware/skills/pocket-integration/assets/pocket-standard/pocket_layout.h) also carries boot assumptions. Matching a slot size alone proves no upgrade compatibility.

On this same Plus, the November CrossPoint Beta 3 samples recorded 72,372 bytes of free internal heap, 50,720 bytes minimum free, a 29,684-byte largest allocation and 13,628,180 bytes of free PSRAM out of 16 MiB. Those are measurements of the installed reader at the time. Neither the link probes nor the combined workload ran on it. The previous 16 MiB stock 2.0.66 backup passed its saved SHA-256 check again. A checksum cannot recover changes made on the device since that backup.

## Regression checks

I rebuilt the existing host tests from an earlier CPYOS prototype outside this repository in a fresh temporary directory with AppleClang and the suite's address and undefined-behavior sanitizers. All eight passed. They cover draft handling, delivery, pairing-link parsing, storage records, text, wire format, tailnet address/interface selection and dictation logic. They exercise neither the physical camera nor a connected service.

```sh
build_dir="$(mktemp -d)"
cmake -S ports/metalio_plus/test -B "$build_dir"
cmake --build "$build_dir" --parallel 3
ctest --test-dir "$build_dir" --output-on-failure
```
