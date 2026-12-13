# Gree protocol reference and source notice

`Hardware/GreeProtocol.c/.h` is a new STM32 C adaptation of the Gree64 protocol, with reference to IRremoteESP8266 Gree/Kelvinator definitions and checksum. These two files are offered under LGPL-2.1-or-later; the license text is in LICENSE_GREE.md. No Arduino/ESP8266 runtime is used.

Reference commit: `1e2f0f3ef0a93cbf2a8ddb2e95130f8f4c584b3f` (accessed 2026-12-13).

- [ir_Gree.cpp](https://github.com/crankyoldgit/IRremoteESP8266/blob/1e2f0f3ef0a93cbf2a8ddb2e95130f8f4c584b3f/src/ir_Gree.cpp): Copyright 2017 Ville Skyttä (scop); Copyright 2017, 2018 David Conran.
- [ir_Gree.h](https://github.com/crankyoldgit/IRremoteESP8266/blob/1e2f0f3ef0a93cbf2a8ddb2e95130f8f4c584b3f/src/ir_Gree.h): Copyright 2016-2022 David Conran.
- [ir_Kelvinator.cpp](https://github.com/crankyoldgit/IRremoteESP8266/blob/1e2f0f3ef0a93cbf2a8ddb2e95130f8f4c584b3f/src/ir_Kelvinator.cpp): Copyright 2016 David Conran.
- [Protocol tests](https://github.com/crankyoldgit/IRremoteESP8266/blob/1e2f0f3ef0a93cbf2a8ddb2e95130f8f4c584b3f/test/ir_Gree_test.cpp): Copyright 2017 David Conran. The independent real-capture fixture is used only in local tests, outside this source upload.

Changes: fixed 8-byte/139-interval C interface; strict header, marks/spaces, block footer and checksum validation; no class/runtime dependency; explicit error codes; no generated default air-conditioner payload; encode only a validated captured state without altering unknown bits. Actual compatibility with the user's YAD0F and air-conditioner remains pending physical verification.

Other existing source and third-party components retain their original notices and licenses, including FreeRTOS/LICENSE.md.
