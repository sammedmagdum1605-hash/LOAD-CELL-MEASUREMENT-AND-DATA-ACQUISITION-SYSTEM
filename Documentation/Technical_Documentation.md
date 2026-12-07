# Load-Cell Measurement & Data-Acquisition System — Technical Documentation

> Text edition of the project technical report. Figures from the original Word document are not embedded in this Markdown edition. Network credentials and local IP settings have been replaced with placeholders for public sharing.

                                       


   LOAD-CELL MEASUREMENT
AND DATA-ACQUISITION SYSTEM
Technical Design, Hardware, Firmware and Operating Documentation


         Controller: ESP32 | Precision ADC: ADS1262 | Storage: microSD


                    Prepared from the supplied final firmware
                 Document version: 1.0 | Date: 07 December 2026


            
                                                           

Document control and important notes
    Item                                                         Description
                                                                 Explain the load-cell system, its hardware, measurement
    Document purpose                                             chain, firmware operation, calibration, data recording and
                                                                 maintenance.
                                                                 The uploaded ESP32/ADS1262 Arduino-style source file is the
    Firmware basis
                                                                 primary implementation reference.
    System name in firmware                                      “ADS1262 2 TON LOAD CELL + SD + WIFI”.
                                                                 2,000 kg (RATED_CAPACITY_KG = 2000.0). This is a firmware
    Rated capacity configured
                                                                 setting, not independent proof of the physical sensor rating.
                                                                 Configured parameters are reported as code settings. Physical
    Important distinction                                        wiring, board revision, sensor datasheet and measured
                                                                 supply/reference voltages must be checked before operation.
                                                                 The Wi-Fi password is intentionally redacted in the source-
    Credential handling                                          code appendix. Enter the actual credential locally; do not
                                                                 distribute it in public documentation.


This document explains what the supplied code does. It does not certify the mechanical assembly, electrical
safety, calibration traceability, accuracy, or suitability for a particular test. The load path, mounting, wiring,
power integrity and calibration weights must be validated on the actual apparatus.


Table of contents
      1. Abstract
      2. Introduction and project overview
      3. Objectives, scope and system capabilities
      4. System architecture
      5. Load-cell measurement principle
      6. Hardware components
      7. ADS1262 configuration and parameters
      8. Power architecture and grounding
      9. Firmware architecture and code walkthrough
      10. Calibration and zero management
      11. Signal processing and force calculation
      12. SD-card logging and file format
      13. Wi-Fi dashboard streaming
      14. Operating procedure and serial commands
      15. Flowcharts
      16. Testing, verification and troubleshooting
      17. Limitations, risks and recommended improvements
      18. Conclusion and maintenance
      Appendix A. Complete firmware source
      List of Figures


                                
                                                     

1. Abstract
This project implements a digital load-cell measurement and data-acquisition system using an ESP32
microcontroller and an ADS1262 precision delta-sigma analog-to-digital converter. The load cell converts
applied mechanical force into a small differential electrical signal. The ADS1262 conditions and digitises this
signal, while the ESP32 performs sampling coordination, digital filtering, tare compensation, calibration-based
conversion to engineering units, force calculation, data logging and communication.

The firmware is configured for a nominal 2,000 kg load-cell capacity and a 2 mV/V sensitivity. It uses a 5 V
excitation setting, a 2.5 V ADC-reference setting, PGA gain of 32, input chopping enabled and a requested
output rate of 100 samples per second. Measurements are written to CSV files on a microSD card. The
firmware also supports live CSV streaming over Wi-Fi/TCP to a dashboard endpoint, persistent calibration
storage in ESP32 non-volatile memory, and a calibration backup file on the SD card.

The software includes guided multi-point calibration, tare, direction checking, optional interpolation, a
moving-average filter, a configurable zero deadband and optional automatic zero tracking. The design is
intended to provide a reusable measurement platform for recording compressive and tensile load data, with
compression represented as positive and tension as negative. Actual performance depends on the selected
load cell, mechanical installation, wiring, reference/excitation integrity, calibration quality and verification
testing.


2. Introduction and project overview
A load cell is a transducer that converts mechanical loading into an electrical output. In a strain-gauge load
cell, deformation of a metal element changes the resistance of bonded strain gauges. The gauges are
commonly connected as a Wheatstone bridge. The bridge produces a small differential voltage that varies
with applied load.

Because the bridge output is typically only a few millivolts at rated load, it cannot normally be measured
accurately by a general-purpose microcontroller ADC without suitable signal conditioning. The ADS1262 is
used as a high-resolution external converter with a programmable gain amplifier (PGA), differential input
selection and digital conversion. The ESP32 manages the converter through SPI and performs the higher-level
measurement and data-management tasks.

The firmware identifies the instrument as a 2-ton load-cell system. The code uses kilograms as the calibration
and display unit, then calculates force in newtons using standard gravitational acceleration. The software's
sign convention is compression positive and tension negative.

2.1 What the system does
   Acquires the differential bridge signal through ADS1262 input AIN0/AIN1.
   Reads the 32-bit conversion result from the ADS1262 using SPI.
   Forms output samples at a requested rate of 100 SPS by averaging ADC conversions over an output
    interval.
   Applies a moving-average digital filter to reduce short-term variation.
   Subtracts the stored tare offset and applies a direction sign convention.
   Converts net ADC counts into kilograms using calibration points, a manually entered factor, or a
    theoretical fallback factor.
   Converts kilograms to newtons using 9.80665 N/kg.
   Records measurements as CSV on a microSD card.

                          
                                                            
      Optionally streams time, force and weight data to a network dashboard over Wi-Fi/TCP.
      Stores calibration and tare information in ESP32 Preferences and backs it up to /cal.txt when the SD card
       is available.


3. Objectives, scope and capabilities
3.1 Objectives
      Build a digital measurement chain for a bridge-type load cell.
      Obtain a stable, calibrated load reading using a precision external ADC.
      Provide a repeatable tare and calibration procedure.
      Record time-stamped, sequential measurement samples for later analysis.
      Provide a live data output path for a dashboard.
      Retain calibration settings after power cycling and provide an SD backup.
      Make the firmware maintainable through clear serial commands and diagnostic reporting.

3.2 Scope of the supplied implementation
    Included in firmware                                          Not established by firmware alone
                                                                  Exact module schematic, analogue supply rails and reference
    ADS1262 SPI setup and register writes
                                                                  wiring
    AIN0/AIN1 input mux selection                                 Load-cell wiring colour code and bridge pinout
    32-bit ADC result acquisition                                 Metrological traceability or certified accuracy
                                                                  Guaranteed noise-free 100 SPS under every operating
    100 SPS requested output and rate measurement
                                                                  condition
                                                                  Mechanical design, load alignment and safe overload
    Calibration, tare and filtering
                                                                  protection
    microSD CSV logging                                           Guaranteed data retention if power is removed during a write
                                                                  Dashboard application implementation or network
    Wi-Fi/TCP CSV streaming
                                                                  availability


4. System architecture
The system is divided into four functional layers: sensing, conversion, embedded processing and
output/storage.

    Layer                                      Element                                  Role
                                                                                        Converts mechanical load into a small
    Sensing                                    Load cell
                                                                                        differential bridge voltage.
                                                                                        Amplifies and digitises the bridge signal;
    Conversion                                 ADS1262
                                                                                        provides conversion-ready indication.
                                                                                        Controls ADC, filters data, applies
    Processing                                 ESP32                                    tare/calibration, calculates kg and N,
                                                                                        manages commands.
                                                                                        Steps down the available DC input to the
    Power                                      Buck converter                           required regulated rail(s), subject to the
                                                                                        actual module design.
                                                                                        Stores CSV measurement logs and
    Storage                                    microSD module
                                                                                        calibration backup.
                                                                                        Sends CSV samples to a configured
    Communication                              ESP32 Wi-Fi/TCP
                                                                                        server IP and port.


                                 
                                                      

4.1 High-level signal and data path

Measurement path
                                     [Mechanical force applied to load cell]
                                                          ↓
                                        [Strain gauges change resistance]
                                                          ↓
                                   [Wheatstone bridge differential mV signal]
                                                          ↓
                                 [ADS1262 input mux + PGA + delta-sigma ADC]
                                                          ↓
                                 [32-bit conversion data read by ESP32 over SPI]
                                                          ↓
                                    [Averaging / requested-rate resampling]
                                                          ↓
                                                [Moving-average filter]
                                                          ↓
                                   [Tare subtraction + direction convention]
                                                          ↓
                                       [Calibration conversion: counts → kg]
                                                          ↓
                                       [Force calculation: kg × 9.80665 → N]
                                                          ↓
                            [Serial display] [microSD CSV] [Wi-Fi/TCP dashboard]
The ADS1262 DRDY pin indicates that a new conversion is ready. The ESP32 waits for DRDY to become low,
then sends the RDATA1 command and reads four data bytes. The firmware accumulates conversions until the
next output time and averages them to form one output sample.

4.2 Main hardware connections stated in code
 Signal / bus                          ESP32 pin                               Purpose
 ADS1262 CS                            GPIO 32                                 SPI chip select
 ADS1262 DRDY                          GPIO 26                                 Data-ready input
 ADS1262 RESET                         GPIO 33                                 Hardware reset control
 ADS1262 START                         GPIO 25                                 ADC start control
 ADS1262 SCK                           GPIO 18                                 SPI clock
 ADS1262 MISO                          GPIO 19                                 SPI data from ADC
 ADS1262 MOSI                          GPIO 23                                 SPI data to ADC
 microSD CS                            GPIO 14                                 SD chip select
 microSD SCK                           GPIO 2                                  Separate HSPI clock
 microSD MISO                          GPIO 15                                 Separate HSPI data to ESP32
 microSD MOSI                          GPIO 4                                  Separate HSPI data from ESP32


The code creates the SD interface as a separate HSPI SPIClass instance and uses the ESP32 default SPI bus for
the ADS1262. Confirm that the physical modules use compatible logic levels and that no pin conflicts exist on
the specific ESP32 board. GPIO 2 and GPIO 15 can have boot-strapping implications on some ESP32 variants;
confirm board-specific requirements.


                        
                                                     

5. Load-cell measurement principle
5.1 Strain-gauge bridge
A strain-gauge load cell contains an elastic metal element. Applied force produces a small elastic deformation.
Strain gauges bonded to the element change resistance in response to that deformation. In a Wheatstone
bridge, these resistance changes unbalance the bridge and create a differential voltage.

For a load cell specified at 2 mV/V, the nominal full-scale bridge output is 2 millivolts for every volt of
excitation. With the firmware's configured excitation of 5 V, the expected nominal full-scale output is:

                                    VOUT,FS = 2 mV/V × 5 V = 10 mV
This is a nominal sensitivity calculation. It assumes the load cell's actual sensitivity is 2 mV/V and that the
voltage measured at the bridge excitation terminals is 5 V.

5.2 Differential measurement
The bridge signal is measured between two analogue input terminals. The code writes 0x01 to REG_INPMUX
and comments this as AIN0/AIN1. The ADS1262 therefore measures a differential input rather than treating
the bridge output as a single-ended voltage. Correct polarity matters: swapping the signal leads can reverse
the sign of the raw counts.

5.3 Counts, tare and engineering units
The ADC produces a signed 32-bit conversion word. The firmware reads the four bytes into a uint32_t and
casts the result to int32_t. It then subtracts the saved tare offset and multiplies by compSign. The resulting net
count is mapped to kilograms using the calibration factor or calibration table.

                       net_counts = compSign × (filtered_counts − tareOffset)

                                  weight_kg = countsToKg(net_counts)

                                       force_N = weight_kg × 9.80665
The variable name weight_kg is used by the firmware, although the system is fundamentally measuring
applied load and converting the calibrated kilogram-equivalent value to force in newtons. The displayed sign
follows the compression-positive convention.


6. Hardware components
6.1 Load cell
Function: The load cell is the primary transducer. It converts the mechanical load applied through its
mounting arrangement into a differential bridge output.

   Rated capacity configured in firmware: 2,000 kg.
   Nominal sensitivity configured in firmware: 2.0 mV/V.
   Bridge excitation configured in firmware: 5.0 V.
   Mechanical loading must be applied along the intended axis and within the manufacturer's rated limits.
   Incorrect mounting, side loading, bending, loose fasteners, uneven contact, temperature gradients or
    cable strain can cause measurement error.


                          
                                                    
The firmware's RATED_CAPACITY_KG and SENSITIVITY_MV_V values must match the actual load-cell
datasheet. A code comment or configured value does not establish the physical sensor's rating.

6.2 ADS1262 precision ADC
Function: The ADS1262 is the precision analogue front end and converter between the load-cell bridge and the
ESP32. It receives the small differential voltage, applies programmable gain, performs delta-sigma conversion
and signals when a new result is ready.

   Interface: SPI, using chip select, clock, MOSI and MISO.
   Data-ready: DRDY is monitored on ESP32 GPIO 26.
   Data width used by the firmware: four bytes, interpreted as a signed 32-bit value.
   Input selection: INPMUX register set to 0x01 (commented as AIN0/AIN1).
   PGA: gain 32, selected through MODE2 high nibble 0x5.
   Input chop: enabled by MODE0 value 0x10.
   ADC self-offset calibration: CMD_SFOCAL1 is issued during startup.
   Data rate: selected dynamically from the requested output rate and chop setting.
The ADS1262 does not directly know the load in kilograms. It only measures voltage and returns digital
counts. Calibration in the ESP32 firmware establishes the relationship between those counts and the known
applied load.

6.3 ESP32 microcontroller
Function: The ESP32 is the system controller. It configures the ADS1262, receives ADC data over SPI, performs
calculations, controls SD-card access, stores settings using Preferences, accepts serial commands and provides
Wi-Fi connectivity.

   Runs the setup() initialisation sequence and the continuous loop().
   Uses SPI for the ADS1262 and a separate HSPI instance for the SD card.
   Uses Preferences/NVS for non-volatile tare and calibration values.
   Uses WiFiClient for TCP streaming to a configured dashboard server.
   Uses Serial at 115200 baud for configuration, status and measurement output.

6.4 Buck converter
Function: A buck converter is a DC-to-DC step-down switching regulator. It reduces a higher DC input voltage
to a lower regulated output voltage. The firmware does not control or identify the buck-converter model; it is
part of the external power hardware.

Its exact input range, output voltage, current rating, ripple, efficiency and thermal limits cannot be inferred
from the source code. Record these from the actual converter module and verify them with a meter and,
where appropriate, an oscilloscope.

   Set the output voltage before connecting sensitive electronics, following the converter manufacturer's
    procedure.
   Confirm that the ESP32 board receives its permitted supply voltage through the correct input pin.
   Confirm the ADS1262 module's analogue supply, digital supply and reference requirements from that
    module's schematic/datasheet.
   Confirm the SD module's supply and logic-level requirements; some microSD breakout boards include a
    regulator and level shifting while others do not.
   Use a common signal ground where required by the circuit architecture, while keeping high-current
    switching return paths away from sensitive analogue measurement paths.

                         
                                                    

6.5 microSD card module

6.6 Assembled prototype and custom PCB
The photograph below shows the prototype assembly with the ESP32 development board, ADS1262 ADC
module, supporting components and terminal connection mounted on the prototype PCB. The image
documents the physical integration; it should not be treated as a substitute for a verified wiring diagram or
electrical inspection.


                           Figure 1. Assembled load-cell data-acquisition prototype.

The PCB layout image records the routing and component-footprint arrangement used in the board design.
Connector labels and track routing should be checked against the final manufactured board and the circuit
schematic before assembly or revision.


                         
                                                        


                  Figure 2. PCB layout showing component footprints, connectors and routed tracks.

Function: The microSD module provides removable non-volatile storage for measurement records. The
firmware initialises it using the SD library over a separate HSPI bus at 4 MHz. It creates sequential filenames
such as /log_0001.csv and writes one CSV record per output sample while recording is active.

      Chip select: GPIO 14; SCK: GPIO 2; MISO: GPIO 15; MOSI: GPIO 4.
      Initialisation: SD.begin(SD_CS, sdSPI, 4000000).
      Logging header: serial_no,time_s,raw,net_counts,weight_kg,force_N.
      File writes are flushed approximately every 5 seconds and when recording stops.
      Calibration backup file: /cal.txt.


7. ADS1262 configuration and parameters
This section separates the exact firmware settings from electrical values that must be verified on the physical
ADS1262 breakout. Register field meanings and supported data rates should always be checked against the
datasheet for the exact ADS1262 device and module revision.

7.1 Configuration summary from the source code
    Parameter                               Firmware value                        Meaning / consequence
    Requested output rate                   SAMPLE_RATE_SPS = 100                 Target rate of final output samples.

                             
                                                      
                                                                              Enables input chopping; code doubles
 Input chop                            CHOP_ENABLE = 1                        the ADC rate requirement to account for
                                                                              the chop setting.
                                                                              For 100 requested SPS with chop divisor
                                                                              2, ADC_NEEDED = 200; the macro selects
 ADC rate selection                    ADC_SPS = 400 SPS
                                                                              the next available configured rate of 400
                                                                              SPS.
                                                                              The code estimates effective conversions
 Effective conversions                 ADC_EFF_SPS = 200
                                                                              per second as ADC_SPS / CHOP_DIV.
                                                                              Input chop enabled, as commented in
 MODE0                                 0x10
                                                                              source.
                                                                              High nibble 0x5 selects gain 32; low
 MODE2                                 0x58
                                                                              nibble 0x8 is selected data-rate code.
                                                                              Used in the theoretical counts-per-kg
 PGA_GAIN                              32.0
                                                                              calculation.
                                                                              Reference voltage assumed by firmware
 ADC_VREF                              2.5 V                                  calculations; must match the actual ADC
                                                                              reference.
                                                                              Load-cell bridge excitation assumed by
 EXCITATION_V                          5.0 V
                                                                              firmware calculations.
 SENSITIVITY_MV_V                      2.0 mV/V                               Nominal load-cell sensitivity setting.
                                                                              Nominal full-scale capacity used by
 RATED_CAPACITY_KG                     2000 kg
                                                                              theoretical calibration.
                                                                              Because selected ADC_SPS is not above
 ADS SPI clock                         100 kHz
                                                                              100.
                                                                              Clock polarity/phase mode used for
 SPI mode                              SPI_MODE1
                                                                              ADS1262 communication.
 ADC result width                      4 bytes                                Four SPI data bytes read after RDATA1.


7.2 Why the ADC rate differs from the output rate
The firmware computes ADC_NEEDED = SAMPLE_RATE_SPS × CHOP_DIV. With a requested output rate of 100
SPS and chop enabled, ADC_NEEDED is 200. The preprocessor selects ADC_SPS = 400 and DR_CODE = 0x8
because 200 is greater than 100 and less than or equal to 400. ADC_EFF_SPS is then 400/2 = 200 conversions
per second. The output scheduler independently creates one output sample every 10,000 microseconds (100
SPS). The loop averages available conversions during each output interval.

Therefore, 100 SPS is the requested output sample rate, not the register's nominal ADC data-rate setting. The
firmware also measures the number of generated output samples per second and prints it in the status report.
Actual throughput may be affected by SPI, SD writes, serial output, Wi-Fi and blocking operations.

7.3 ADS1262 register and command use
 Register / command                    Code action                            Purpose in this firmware
                                                                              Prints the device ID register for a basic
 REG_ID (0x00)                         Read at startup
                                                                              communication check.
                                                                              Sets the interface register to the selected
 REG_INTERFACE (0x02)                  Write 0x00
                                                                              default configuration.
                                                                              Enables input chopping per source
 REG_MODE0 (0x03)                      Write MODE0_VALUE = 0x10
                                                                              comment.
 REG_MODE2 (0x05)                      Write MODE2_VALUE = 0x58               Sets PGA gain 32 and data-rate code 0x8.
                                                                              Selects AIN0/AIN1 as annotated in the
 REG_INPMUX (0x06)                     Write 0x01
                                                                              source.
                                                                              Stops conversion before changing
 CMD_STOP1 (0x0A)                      Sent before configuration
                                                                              configuration.
 CMD_SFOCAL1 (0x19)                    Sent during startup                    Requests self offset calibration.
 CMD_START1 (0x08)                     Sent after calibration                 Starts conversion.

                         
                                                       
    CMD_RDATA1 (0x12)                    Sent before reading four bytes         Reads the conversion result.
    CMD_RREG / CMD_WREG                  Used by register helpers               Read and write ADC registers.


7.4 PGA gain and input range
The firmware uses a gain of 32. The PGA amplifies the differential bridge signal before conversion, improving
the use of the ADC input range for a low-level sensor signal. Higher gain also reduces the allowable input-
voltage range before clipping or saturation. The maximum permissible differential and common-mode input
levels depend on the ADS1262 supply and input specifications; verify these from the datasheet and the
breakout-board circuit.

With 2 mV/V sensitivity and 5 V excitation, the nominal full-scale bridge output is 10 mV. At gain 32, the ideal
amplified differential signal would be approximately 320 mV. This arithmetic is illustrative; the ADS1262's
actual usable input range, reference configuration, offset and headroom must be checked against the device
specifications.

7.5 Reference voltage versus excitation voltage
These two voltages have different roles and must not be confused:

     Excitation voltage powers the load-cell bridge. The code assumes 5.0 V.
     ADC reference voltage defines the voltage scale used by the converter. The code assumes 2.5 V.
The code's theoretical slope calculation uses both values. If the actual excitation differs from 5 V, or the actual
ADC reference differs from 2.5 V, the theoretical counts-per-kilogram estimate will be wrong. A ratiometric
measurement arrangement can reduce sensitivity to excitation variation, but the supplied code's calculations
must not be assumed to implement ratiometric compensation unless the physical reference wiring and ADC
configuration demonstrate it.

7.6 Theoretical calibration factor
The firmware computes a fallback theoretical slope in computeDefaultSlope():

                   fsFraction = (sensitivity_mV_V / 1000) × excitation_V × PGA_gain / ADC_VREF

                           defaultSlope = fsFraction × 2,147,483,648 / rated_capacity_kg

This is a theoretical fallback and the code explicitly labels it NOT CALIBRATED. A real calibration using known
loads is preferred. The formula assumes the selected full-scale code convention and ADC input scaling
represented in the firmware; validate it against the ADS1262 transfer function and measured hardware
before relying on the theoretical value.

7.7 ADC initialisation sequence
1.    Start Serial at 115200 baud and load stored calibration/tare values.
2.    Configure chip-select, reset, start and DRDY pins.
3.    Initialise the ESP32 SPI bus for ADS1262.
4.    Pulse RESET low, then return it high and wait for device startup.
5.    Read and print the ID register.
6.    Write interface and input-mux registers.
7.    Send STOP1, configure MODE0 and MODE2.
8.    Send SFOCAL1 and wait approximately 3 seconds.
9.    Send START1 and allow the converter to settle.


                           
                                                        

8. Power architecture and grounding
The source code does not include a schematic or define the buck converter's output rails. A final hardware
document should include a measured power-tree diagram. The following is a functional description only:

Power distribution – verify against the actual build
                                                    [DC input source]
                                                            ↓
                                      [Buck converter: regulated output voltage(s)]
                                                            ↓
                        [ESP32 board supply] [ADS1262 module supply] [microSD module supply]
                                                            ↓
                       [Common reference/ground arrangement as required by module interfaces]
                                                            ↓
                       [Analogue bridge excitation and ADC reference must be separately identified]
Do not assume the ADS1262 reference is 5 V merely because the load-cell excitation is 5 V. The supplied
firmware assumes ADC_VREF = 2.5 V. Confirm the actual reference source and measure it at the ADC
reference pins or module test points. Likewise, measure the excitation voltage at the load-cell terminals under
operating conditions.

8.1 Practical noise-control considerations
      Keep load-cell differential signal wiring short, twisted and routed away from switching-regulator
       inductors and high-current wiring.
      Use the recommended cable shield termination for the load-cell installation; avoid creating unintended
       ground loops.
      Decouple the analogue and digital supply pins as specified by the ADS1262 and breakout documentation.
      Ensure the buck converter can supply transient current demanded by the ESP32 Wi-Fi radio and SD-card
       writes.
      Check for ground offset between the load-cell bridge, ADC and ESP32.
      Secure connectors and provide strain relief so mechanical cable movement does not appear as signal
       drift.


9. Firmware architecture and code walkthrough
The firmware is written in C++ for the Arduino-ESP32 environment. It uses SPI, Preferences, FS, SD and WiFi
libraries. The program is organised into configuration macros, global state, low-level ADC routines, signal
processing, storage/network functions, calibration logic, serial command handling, setup() and loop().

9.1 Included libraries
    Library                                                     Purpose
    SPI.h                                                       SPI transactions with ADS1262 and the separate SD SPI bus.
                                                                Stores calibration and tare values in ESP32 non-volatile
    Preferences.h
                                                                storage.
    FS.h                                                        File-system abstractions used by SD file operations.
    SD.h                                                        Initialises the microSD card and reads/writes files.
                                                                Connects ESP32 to a Wi-Fi network and provides TCP client
    WiFi.h
                                                                functionality.


                             
                                                          

9.2 Configuration macros
The #define section centralises settings so the build can be adjusted without editing the measurement
algorithms. Key groups include sample rate/chop, dashboard network settings, zero behaviour, SPI pins, SD
pins, ADS1262 commands/registers, load-cell characteristics, filter length, calibration limits and timing
constants.

The firmware uses compile-time selection for ADC data rate. If SAMPLE_RATE_SPS or CHOP_ENABLE is
changed, the preprocessor recalculates ADC_SPS, DR_CODE, ADC_EFF_SPS and timing-related constants. The
actual achieved output rate must still be checked using the measuredSps diagnostic.

9.3 Global variables and structures
 Variable / structure                                           Role
                                                                Stores a known calibration load in kg and corresponding net
 Point { kg, net }
                                                                ADC counts.
                                                                Calibration-point array and number of valid points; maximum
 pts[MAX_POINTS], nPts
                                                                20.
                                                                Calculated, theoretical and manually supplied counts-per-kg
 slope, defaultSlope, manualSlope
                                                                factors.
 tareOffset, tareAnchor, tareValid                              Current zero count, anchor zero and validity flag.
 compSign                                                       Direction multiplier; normally +1 or -1.
 aztOn, aztCount, aztAcc                                        Automatic zero tracking enable and accumulation state.
 filterBuf, filterIndex, filterCount                            Moving-average filter buffer and indices.
 sdOK, logging, logFile                                         SD initialisation and active logging state.
 sampleNo, timeZeroUs, nextOutUs                                Output sample sequence and timing scheduler.
                                                                Accumulates ADC conversions before generating an output
 accSum, accCount
                                                                sample.
 measuredSps                                                    Measured output samples generated per second.
 netEnabled, tcp, sentOK, sentFail                              Network streaming state and diagnostics.


9.4 Low-level ADS1262 communication functions
sendCommand(uint8_t c)
Begins an SPI transaction using adsSettings, pulls ADS_CS low, transfers one command byte, releases chip
select and ends the transaction. A short 20 microsecond delay follows. It is used for commands such as STOP1,
START1 and SFOCAL1.

readRegister(uint8_t a)
Sends the RREG command combined with the register address, sends the register-count byte (0x00 for one
register in this implementation), then clocks out and returns one register byte.

writeRegister(uint8_t a, uint8_t v)
Sends WREG plus the address, sends the count byte and then the value. It ends the SPI transaction and adds a
short delay.

readADC1()
Sends RDATA1, waits briefly, reads four bytes and assembles them into a 32-bit word using left shifts and
bitwise OR. The word is cast to int32_t so that negative conversion values are represented as signed values.


                               
                                                     
waitForDRDY(timeoutMs)
Polls the DRDY input until it becomes LOW, which the firmware treats as data ready. If the signal does not
arrive before the timeout, it returns false. This protects the loop from waiting forever, although the current
loop reports a timeout and then delays one second.

9.5 Statistics and sample discard
readStats(samples, mean, sd, drift) collects a defined number of conversions and calculates the mean, sample
standard deviation and a simple first-half-versus-second-half drift estimate. It uses an online mean/variance
update to avoid storing every sample. discardSamples(n) reads and throws away n conversions, typically
allowing the analogue signal to settle before tare or zero checks.

9.6 Digital moving-average filter
filterUpdate(v) inserts a new raw sample into a circular buffer, advances the index, updates the number of
valid entries and calculates the arithmetic mean of the buffer. FILTER_SAMPLES is derived from 80% of the
requested sample rate and limited to a range of 1 to 64. At the configured 100 SPS, FILTER_RAW is 80 and the
limit sets FILTER_SAMPLES to 64. This is a 64-output-sample moving average once the buffer is full.

A moving average reduces random variation but adds delay. At 100 output samples per second, a full 64-
sample window spans approximately 0.64 seconds of sample history. This affects how quickly the displayed
value follows a changing load.

9.7 Calibration mathematics
computeDefaultSlope() calculates the theoretical fallback counts-per-kilogram factor from sensitivity,
excitation, PGA gain, reference voltage and rated capacity. impliedMvV() performs the reverse calculation for
a selected slope, and printSanity() compares the implied sensitivity with the nominal 2 mV/V setting. A
deviation greater than 30% triggers a warning.

sortPoints() orders calibration points by applied kg. recompute() calculates a zero-intercept least-squares
slope using sum(kg × counts) / sum(kg²), and prepares arrays for optional piecewise interpolation.
activeSlope() chooses the calibration-point slope first, then a manual factor, then the theoretical fallback.
slopeSource() reports which source is active.

countsToKg(net) uses a straight-line conversion when there are no points or interpolation is disabled. If
interpolation is enabled and calibration points are available, it selects a segment and linearly interpolates
between adjacent calibration points.

9.8 Persistent storage functions
savePoints() stores calibration points, interpolation mode, direction sign, manual factor, direction-version
marker and code version in ESP32 Preferences. loadPoints() checks CODE_VER and restores the saved values if
compatible. If the code version differs, it resets calibration and tare data to defaults. This is why the source
comment warns not to change CODE_VER casually.

saveTare() stores tareOffset and tareValid. calBackupSave() writes a human-readable backup file named
/cal.txt to the SD card. calRestoreFromSD() parses this backup if flash calibration is unavailable. The firmware
therefore has two persistence paths: ESP32 NVS and an SD-card backup.


                          
                                                      

9.9 Tare and zero functions
doTare() discards settling samples, collects an averaging window, assigns the mean ADC count to tareOffset
and tareAnchor, marks the tare valid and saves it. It also resets the moving-average filter and zero-tracking
accumulators.

zeroCheck() measures the current zero shift relative to the saved tare and reports a warning if the absolute
shift exceeds ZERO_WARN_KG (2 kg). It does not modify the tare.

bootZero() uses a saved tare if available. At startup it measures the cell; if the shift is within
AUTOZERO_AT_BOOT_KG (5 kg), it recaptures the zero. If the difference is larger, it assumes a load may be
present and keeps the saved zero.

zeroTrack() is optional and disabled by default. If enabled, it only operates when the raw converted reading
remains within AZT_BAND_KG (0.2 kg) for a hold period of approximately 10 seconds. It adjusts the tare
gradually but limits movement to AZT_MAX_DRIFT_KG (2 kg) from tareAnchor. This feature should be
validated carefully because automatic zero tracking can conceal very small sustained loads if enabled.

9.10 Calibration workflow functions
doAddPoint(kg, replace) captures a stable ADC mean for a known compressive load, converts it to net counts
and stores the kg/count pair. guidedCalibration() guides the operator through an empty-cell tare followed by
one or more known compression loads. doCheck(kg) checks a known load against the active conversion
without adding it to calibration. directionCheck() checks that compression produces a positive net reading.

9.11 SD functions
initSD() starts the SD SPI bus and attempts to initialise the card at 4 MHz. startLogging() allocates a new
sequential CSV filename, writes the header, resets sample timing and starts recording. stopLogging() flushes
and closes the file. logSample() formats one CSV row and writes it; a write error closes the file and disables
logging. dumpLastLog() prints the last log file over Serial. listFiles() prints filenames and sizes.

9.12 Wi-Fi and dashboard functions
connectWiFi() joins the configured Wi-Fi network and prints the ESP32 IP address. wifiMaintain() periodically
checks connectivity and attempts reconnection. tcpEnsure() connects to SERVER_IP and SERVER_PORT, sends
a CSV header and applies a retry delay after failure. streamSample() formats each network sample as
Time_s,Force_N,Weight_g and sends it over TCP. The dashboard server must be reachable on the same
network and accept the expected CSV stream.

9.13 Serial command parser
handleSerial() reads a newline-terminated command, trims whitespace and dispatches by its first character.
Numeric suffixes are parsed as float values. The serial monitor must use 115200 baud and newline line
endings, as stated in the source comments.

9.14 setup() function
10. Starts Serial and prints the system banner and configured sampling/sign convention.
11. Computes the theoretical default slope.
12. Opens Preferences and loads calibration/tare values.
13. Configures ADS1262 and SD pins.
14. Starts the ADS SPI bus and resets the converter.
15. Reads the ADS1262 ID, configures interface, input mux, mode registers and self-offset calibration.

                          
                                                      
16. Starts ADC conversions.
17. Initialises the SD card and restores or saves the calibration backup as needed.
18. Connects Wi-Fi and optionally starts dashboard streaming automatically.
19. Performs boot-zero handling, prints settings and calibration report.
20. Initialises sample timing and starts SD logging automatically if SD_AUTOSTART is enabled.

9.15 loop() function
The main loop checks serial commands and maintains Wi-Fi. It waits for ADC data-ready, reads a conversion
and adds it to an accumulator. When the output interval has elapsed, it averages the accumulated ADC
readings, increments the sample number, updates the measured output rate, applies the moving-average
filter, calculates net counts, performs optional zero tracking, converts to kg and N, prints the sample when the
serial print interval is due, writes it to the SD card if logging is active and streams it if the network interval is
due.

This is the continuous operating cycle of the instrument. Functions such as SD flush, serial output and
network connection can take time, so actual timing should be measured under the exact combination of
logging and streaming enabled.


10. Calibration and zero management
10.1 Guided calibration command: c
The guided process asks the operator to remove all load, press Enter, and allow the program to tare. It then
asks for known compressive loads in kilograms. For each point, the operator enters the applied load value
after the load has settled. At least one point is required; two or more well-spaced points are recommended for
evaluating linearity and reducing sensitivity to a single point.

10.2 Calibration-point model
Each point contains the known applied load in kg and the measured net ADC counts. The straight-line fit is
constrained through zero after tare. The slope is therefore a counts-per-kg factor. The code's least-squares
calculation gives greater influence to higher-load points because the sums include kg squared; calibration
loads should be applied safely and should cover a useful portion of the intended operating range.

10.3 Tare command: t
Tare must be performed with the load cell unloaded and mechanically settled. The code discards
SETTLE_SAMPLES, then averages AVERAGE_SAMPLES. With ADC_EFF_SPS = 200, these constants correspond
to 600 settling conversions and 2,000 averaging conversions. The tare value is saved to Preferences and the SD
backup when available.

10.4 Known-load check: k<kg>
The k command evaluates a known load using the active calibration but does not save a new calibration point.
Use a verification load that was not used to fit the calibration. Record the applied reference load, displayed
load, error and percentage error.

10.5 Direction convention
The intended convention is compression positive and tension negative. The e command asks the operator to
apply compression and checks the sign. The v command flips the sign and clears calibration points/manual

                          
                                                        
slope because the existing calibration depended on the previous direction. After changing direction,
recalibrate and verify.

10.6 Important calibration precautions
      Use known loads with traceable or independently verified values where accuracy matters.
      Apply load axially through the intended load path; avoid side loads and impact loading.
      Allow the reading to settle before capturing each point.
      Use multiple points distributed across the intended measurement range.
      Do not exceed the load cell, fixture, fastener or structural rating.
      Verify both increasing and decreasing load behaviour if hysteresis matters.
      Check zero return after unloading and repeat the verification at several points.
      Keep calibration records with date, equipment, reference masses/force standard, operator and
       environmental conditions.


11. Signal processing and force calculation
11.1 Output resampling
The code defines OUTPUT_PERIOD_US = 1,000,000 / SAMPLE_RATE_SPS. At 100 SPS, the period is 10,000
microseconds. ADC conversions arriving between output deadlines are accumulated and averaged. This
produces one output value per scheduled interval, provided the loop keeps up.

11.2 Filtering and display rounding
The moving average is followed by conversion to kilograms. The displayed value is rounded to 0.01 kg using
DISPLAY_RES_KG. Values whose magnitude is below ZERO_DEADBAND_KG = 0.02 kg are displayed as exactly
zero. The code then calculates newtons as kg × 9.80665.

11.3 Sign interpretation
    Displayed sign                                            Meaning in this firmware
    Positive (+)                                              Compression
    Negative (−)                                              Tension
    Zero                                                      Within the configured display deadband or no net load


This sign convention is a software convention. The physical sign depends on wiring polarity, mounting
orientation and compSign. Confirm it using the e direction-check command before collecting project data.

11.4 Sample timing
timeZeroUs is used as the time origin for SD records. sampleNo increments once per generated output sample.
measuredSps counts generated output samples over approximately one-second windows. The dashboard time
uses millis()/1000.0, so it is elapsed ESP32 uptime in seconds rather than wall-clock date/time. No real-time
clock or network time synchronisation is implemented in this source.


                             
                                                       

12. SD-card logging and file format
12.1 Automatic and manual recording
SD_AUTOSTART is set to 1. If the SD card initialises successfully during startup, the firmware automatically
begins recording. The r command toggles recording on and off. Each start creates a new file with an
incrementing log number stored in Preferences.

12.2 CSV columns
 Column                                 Description                              Unit / format
 serial_no                              Sequential output sample number          Integer
 time_s                                 Elapsed time from logging start          Seconds, 4 decimals
                                        Averaged ADC output before tare/filter
 raw                                                                             ADC counts
                                        conversion path
                                        Filtered counts after tare subtraction
 net_counts                                                                      ADC counts
                                        and sign convention
 weight_kg                              Calibrated signed load value             kg, 2 decimals
 force_N                                Calculated signed force                  N, 2 decimals


The raw field is the averaged ADC result before the moving-average filter. net_counts is derived from the
filtered value minus tare and multiplied by compSign. The CSV therefore retains both a less-processed count
value and the processed signed net count.

12.3 File durability
The firmware flushes the log approximately every 5,000 ms and when recording stops. If the card is removed,
full or fails during a write, the code detects a short write, closes the file and disables logging. A sudden power
loss between flushes can still lose the most recent buffered records. Use a reliable card, proper power supply
and safe shutdown procedure.

12.4 Calibration backup
The /cal.txt backup stores a format identifier, direction version, sign, manual slope, tare, tare-valid flag,
interpolation flag and calibration points. At startup, if no point/manual calibration is present in flash and the
SD backup exists, the firmware attempts to restore it.


13. Wi-Fi dashboard streaming
The source sets STREAM_WIFI = 1 and NET_AUTOSTART = 1. The ESP32 attempts to connect to the configured
Wi-Fi network during startup and automatically enables network streaming. The TCP destination is
configured by SERVER_IP and SERVER_PORT. The code comments specify that SERVER_IP must be the laptop's
Wi-Fi IPv4 address, not localhost.

Each streamed record contains three fields: Time_s,Force_N,Weight_g. Weight is converted from kilograms to
grams by multiplying by 1000. The timestamp is elapsed ESP32 uptime. The dashboard must listen for a TCP
connection on the configured port and parse newline-delimited CSV records.

The Wi-Fi SSID, password, server IP and port are build-time settings in the source. The password has been
redacted in this shareable document. Keep credentials out of public source repositories and shared reports.

The dashboard screenshot below illustrates the graphical monitoring interface, including the live telemetry
panels, time-series plot, test controls, recording controls and system log. The values visible in the screenshot

                          
                                                      
are illustrative of the captured interface state and should not be presented as certified test results unless
supported by a corresponding test record.


                           Figure 3. AeroCore motor static-test dashboard interface.


14. Operating procedure and serial commands
14.1 Startup checklist
21. Inspect the load cell, mounting hardware, wiring and connectors.
22. Confirm the mechanical stand is unloaded before startup zero capture.
23. Confirm the buck-converter output and all module supply rails with a meter.
24. Confirm the ADC reference and bridge excitation voltages independently.
25. Insert a compatible, formatted microSD card.
26. Power the system and wait for ADS1262 initialisation, SD status and zero procedure.
27. Send p to inspect settings, ADC register values, tare status, SD status and Wi-Fi state.
28. Send e with a controlled compressive load to verify the sign convention.
29. Verify the reading with a known load before formal data collection.

14.2 Serial command reference
 Command                                Action                                 Notes
                                                                               Replaces old calibration when new point
 c                                      Start guided calibration
                                                                               is saved; use known compression loads.
 e                                      Direction check                        Compression should read positive.
                                                                               Only with the stand empty and stable;
 t                                      Tare / zero
                                                                               saved permanently.
                                                                               Reports shift relative to saved tare; does
 z                                      Zero check
                                                                               not change tare.
 g                                      Toggle zero tracking                   Off by default; enable only after
                          
                                                       
                                                                                validation.
                                                                                Clears calibration points/manual slope;
 v                                    Flip direction
                                                                                recalibration required.
 a<kg>                                Add calibration point                     Example: a20.
 k<kg>                                Check known load                          Example: k100; saves nothing.
                                                                                Example: s135000; clears calibration
 s<factor>                            Set manual counts/kg
                                                                                points.
 l                                    List calibration report                   Shows points, slope and error report.
 d<n>                                 Delete calibration point                  Point numbering begins at 1.
 x                                    Delete all calibration                    Clears points and manual factor.
 i                                    Toggle interpolation                      Default is OFF (straight-line fit).
                                                                                Includes requested/measured rate and
 p                                    Print settings
                                                                                ADC register values.
 r                                    Start/stop SD recording                   New file each time recording starts.
                                                                                Stops active recording before dumping
 w                                    Print last log file
                                                                                the file.
 f                                    List SD files                             Prints file names and sizes.
 n                                    Toggle live streaming                     Network stream state.
                                                                                Only active when STREAM_SERIAL is
 m                                    Change USB serial output mode
                                                                                compiled as 1.


Serial monitor settings: 115200 baud and line ending Newline. Commands are case-sensitive in the supplied
parser.


15. Flowcharts
A. Firmware startup
                                                  [Power on / reset]
                                                            ↓
                                    [Start Serial; compute theoretical slope]
                                                            ↓
                                 [Open Preferences; load calibration and tare]
                                                            ↓
                                       [Configure pins and ADS1262 SPI]
                                                            ↓
                                      [Reset ADC; read ID; write registers]
                                                            ↓
                                       [Self-offset calibration; start ADC]
                                                            ↓
                                [Initialise SD; restore/save calibration backup]
                                                            ↓
                                [Connect Wi-Fi; enable streaming if configured]
                                                            ↓
                             [Boot-zero check / auto recapture if within threshold]
                                                            ↓
                                 [Print diagnostics; start SD logging if enabled]
                                                            ↓
                                              [Enter continuous loop]


                        
                                               

B. Continuous measurement loop
                            [Handle serial commands and maintain Wi-Fi]
                                                   ↓
                                    [Wait for ADS1262 DRDY = LOW]
                                                   ↓
                                     [Read 32-bit ADC conversion]
                                                   ↓
                            [Accumulate conversions until output deadline]
                                                   ↓
                                 [Average conversions → raw sample]
                                                   ↓
                                    [Update measured output SPS]
                                                   ↓
                                        [Moving-average filter]
                                                   ↓
                             [Tare subtraction + compression/tension sign]
                                                   ↓
                                  [Optional automatic zero tracking]
                                                   ↓
                           [Convert counts → kg; round and apply deadband]
                                                   ↓
                                         [Calculate force in N]
                                                   ↓
                           [Serial output / SD log / Wi-Fi stream as enabled]
                                                   ↓
                                                [Repeat]


C. Guided calibration
                                                [Send c]
                                                   ↓
                                     [Remove all load; press Enter]
                                                   ↓
                                     [Discard settling conversions]
                                                   ↓
                                [Average empty-cell signal → tare offset]
                                                   ↓
                         [Apply known compressive load and wait for settling]
                                                   ↓
                                       [Enter known load in kg]
                                                   ↓
                         [Capture mean ADC counts and calculate net counts]
                                                   ↓
                                        [Store calibration point]
                                                   ↓
                                           {Another point?}
                                                   ↓
                               [Yes → capture next point]   [No → finish]

                    
                                                     
                                                          ↓
                             [Sort points; compute slope; save to flash and SD backup]
                                                          ↓
                                     [Verify with an independent known load]


D. SD logging
                                           [SD initialisation successful?]
                                                          ↓
                                            [No → logging unavailable]
                                                          ↓
                                   [Yes → allocate next /log_NNNN.csv filename]
                                                          ↓
                                [Write CSV header and reset sample/time counters]
                                                          ↓
                               [For each output sample: format and write CSV row]
                                                          ↓
                                        [Every 5 seconds: flush file buffer]
                                                          ↓
                                          [Stop command or write error]
                                                          ↓
                                      [Flush and close file; report row count]


E. Calibration persistence
                                   [Startup: read CODE_VER from Preferences]
                                                          ↓
                                                  {Version valid?}
                                                          ↓
                  [Yes → restore points, slope, sign, tare] [No → reset calibration/tare defaults]
                                                          ↓
                                                   [Initialise SD]
                                                          ↓
                                   {Flash calibration absent and /cal.txt exists?}
                                                          ↓
                  [Yes → parse and restore SD backup] [No → continue with flash/default values]
                                                          ↓
                     [On calibration/tare update: save Preferences and SD backup if available]


16. Testing, verification and troubleshooting
16.1 Recommended verification matrix
 Test                                  Method                                    Expected observation / record
                                       Read ID register and inspect              Stable, plausible register values; no SPI
 ADC communication
                                       MODE0/MODE2 with p                        communication fault.
                                       Observe continuous conversions and        No repeated DRDY timeouts; measured
 DRDY operation
                                       measuredSps                               rate near intended output rate.
 Empty zero                            Run t with stand unloaded; then z         Small zero shift and stable noise.
 Direction                             Apply a controlled compression load;      Positive net counts and positive kg.

                         
                                                            
                                             send e
                                             Use multiple known loads across the           Record indicated load, reference load
    Calibration linearity
                                             range                                         and error at each point.
                                             Use a known load not used for                 Quantified error; no recalibration point
    Independent verification
                                             calibration; send k<kg>                       added.
    Zero return                              Load, unload, wait and run z                  Reading returns close to zero.
                                             Start/stop with r; inspect file using f and   CSV header and complete rows; correct
    SD logging
                                             w                                             units and increasing serial number.
                                             Save tare/calibration, power down,            Saved values restored; verify SD backup
    Power-cycle persistence
                                             restart and inspect p                         recovery separately.
                                             Check server listener and enable n if         CSV header and newline-delimited
    Wi-Fi streaming
                                             needed                                        samples arrive at configured endpoint.
                                                                                           No unacceptable rate loss, timeouts or
    Combined-load test                       Log while streaming and printing
                                                                                           missing records.


16.2 Common symptoms
    Symptom                                  Possible causes to investigate                Checks
                                             No bridge excitation, incorrect input         Measure excitation and bridge
    Reading fixed at zero                    pair, open bridge, wrong mux/polarity,        differential output; verify DRDY, ID and
                                             ADC not converting, tare absorbs load         registers; inspect wiring and direction.
                                                                                           Compare bridge excitation and ADC
                                             Temperature, mechanical settling,
                                                                                           reference over time; inspect cable and
    Reading drifts                           unstable excitation/reference, poor
                                                                                           fixture; review raw counts and standard
                                             connections, noise, mounting stress
                                                                                           deviation.
                                                                                           Apply controlled compression and run e;
                                             Signal leads reversed, mechanical
    Wrong sign                                                                             use v only if appropriate, then
                                             orientation, compSign setting
                                                                                           recalibrate.
                                             Incorrect known mass, wrong rated             Check actual datasheet values and
                                             capacity/sensitivity, wrong                   measured voltages; repeat multi-point
    Large calibration error
                                             VREF/excitation assumptions,                  calibration and independent
                                             nonlinearity or mechanical friction           verification.
                                             SPI wiring, CS/reset, power, logic level,     Check supply, common ground, pin
    ADS ID unexpected / no response
                                             SPI mode or module issue                      mapping and SPI signals.
                                             ADC not started, incorrect DRDY wiring,
                                                                                           Check START, DRDY pin and ADC
    DRDY timeout                             conversion configuration or hardware
                                                                                           register readback.
                                             fault
                                             Card format, wiring, power, CS conflict,      Check card, module voltage, pin map
    SD init failure                          module logic-level mismatch, card             and SPI bus; verify the separate HSPI
                                             incompatibility                               pins.
                                             Power removed before flush, card full,        Use safe stop with r; check capacity and
    Corrupt or incomplete final CSV
                                             poor card or write interruption               supply stability.
                                             Wrong SSID/password, server IP/port,
                                                                                           Check ESP32 IP/RSSI, laptop IP, TCP
    Wi-Fi stream unavailable                 firewall, server not listening or network
                                                                                           listener and firewall.
                                             isolation
                                                                                           Compare p measured SPS with
                                             Blocking SD/serial/Wi-Fi operations, SPI
    Actual rate below target                                                               logging/streaming on and off; profile
                                             delays or scheduling load
                                                                                           operations.


16.3 Critical configuration checks before use
      Confirm that ADC_VREF = 2.5 V matches the actual ADS1262 reference source and wiring.
      Confirm that EXCITATION_V = 5.0 V matches the voltage measured at the load-cell bridge terminals.
      Confirm that the actual load cell is rated for 2,000 kg and has 2 mV/V sensitivity.
      Confirm that the ADS1262 module supports the supply and input conditions used with PGA gain 32.
      Confirm the register values by reading them back; the firmware prints MODE0 and MODE2 in p.

                               
                                                     
   Perform physical calibration and independent verification; do not rely only on defaultSlope.


17. Limitations, risks and recommended improvements
17.1 Current implementation limitations
   The source uses compile-time constants for load-cell capacity, sensitivity, excitation and ADC reference; it
    does not measure these voltages automatically.
   The fallback theoretical slope is not a substitute for calibration with known loads.
   The code's displayed/logged elapsed time is uptime, not calendar date/time.
   The moving-average filter smooths noise but introduces response delay.
   Automatic zero tracking is disabled by default; if enabled, it should be tested for the smallest load that
    must be detected.
   SD logging is buffered and may lose recent data if power is abruptly removed.
   Wi-Fi/TCP availability depends on the network and external dashboard server.
   The code does not implement a complete fault-safe state machine for every possible sensor, wiring,
    overload or power fault.
   The code's loop includes blocking operations, so the achieved output rate must be measured under the
    intended operating configuration.

17.2 Recommended engineering improvements
   Add a hardware schematic showing load-cell bridge wiring, ADS1262 module, exact reference source,
    buck converter rails, ESP32 and SD module.
   Record the exact ADS1262 breakout-board manufacturer/model and verify its reference and supply
    architecture.
   Add a startup self-test for ADC ID, register readback, DRDY timeout, SD availability and calibration
    validity.
   Add explicit ADC saturation/overrange detection and invalid-sensor detection.
   Add a real-time clock or network time synchronisation if calendar timestamps are required.
   Add a robust ring buffer or task-based architecture if strict sample timing is required while writing SD
    and streaming Wi-Fi.
   Add a configurable logging flush policy and a controlled shutdown indication.
   Store calibration metadata such as date, operator, reference load identification and calibration
    temperature.
   Add calibration uncertainty, repeatability, hysteresis and linearity tests.
   Consider a watchdog and explicit error codes for unattended operation.
   Protect the load cell mechanically against overload and side loading; software cannot replace mechanical
    protection.


18. Conclusion and maintenance
The supplied firmware implements a complete embedded load-cell acquisition workflow around an ESP32
and ADS1262. It reads a differential bridge signal, filters and calibrates the digital data, applies tare and sign
convention, calculates load and force, and routes results to serial output, microSD storage and an optional Wi-
Fi dashboard. Calibration and tare are retained in non-volatile storage with an SD-card backup path.


                          
                                                    
For reliable engineering use, the most important next steps are to confirm the physical ADC reference and
load-cell excitation, verify the actual sensor rating and sensitivity, inspect the exact module wiring, perform
multi-point calibration and independent verification, and measure the achieved sample rate under the final
logging/streaming configuration. Maintain calibration records and inspect mechanical mounting, connectors,
SD-card health and power rails periodically.

Routine maintenance checklist
   Inspect load-cell mounting bolts, load path and mechanical condition.
   Check cables, connectors, shielding and strain relief.
   Measure and record bridge excitation and ADC reference.
   Check zero stability before each test series.
   Verify with a known reference load at a defined interval.
   Inspect SD card capacity and periodically copy log files to a separate backup.
   Check Wi-Fi/dashboard connectivity before a test requiring live monitoring.
   Keep firmware version and calibration records together.


                         
                                                                      

Appendix A. Complete firmware source
The following listing is the supplied firmware source, included so that another engineer can refer to the exact
implementation. The Wi-Fi password has been redacted for safe sharing; restore the credential locally before
compiling. No other intentional functional edits have been made to the listing.
#include <SPI.h>
#include <Preferences.h>
#include <FS.h>
#include <SD.h>
#include <WiFi.h>

// =====================================================
// ESP32 + ADS1262 - 2 TON LOAD CELL (AUTO-ZERO VERSION, FIXED)
// GUIDED CAL + PERMANENT CALIBRATION + ZERO + SD LOGGING + DASHBOARD
// + ANY SAMPLING RATE + SERIAL NUMBER + TIME STAMP
// + SIGN CONVENTION: COMPRESSION = POSITIVE (+) TENSION = NEGATIVE (-)
//
// FIX in this version (values stuck at 0):
// - zero tracking is OFF by default and can no longer absorb a real load
// (smaller band, and limited to AZT_MAX_DRIFT_KG from the set zero)
// - SERVER_IP leading space removed
// - smaller zero deadband
//
// DO NOT change CODE_VER and DO NOT recalibrate unless you want to.
//
// Serial Monitor: 115200 baud, line ending = "Newline"
//
// c       GUIDED calibration (do this ONCE, with COMPRESSIVE loads)
// e       direction check: apply a COMPRESSION load, it must read +
// t      tare (zero) - stand EMPTY, saved
// z       zero check vs saved tare (changes nothing)
// g       toggle automatic zero tracking
// v       flip load direction (+/-) and clear points
// a<kg>      add one calibration point (a20, a500 ...)
// k<kg>      check a known load: shows error, saves nothing
// s<factor> set factor manually in counts/kg
// l      list points + error report
// d<n>       delete point n
// x       delete ALL calibration
// i      toggle interpolation (default OFF = straight-line fit)
// p       print settings (also shows the measured output rate)
// r       start / stop SD recording (new file each start)
// w        print the last log file to Serial
// f      list files on SD card
// n       start / stop live streaming to dashboard
// m        change USB serial output: readable / dashboard CSV / both
// =====================================================

// ================= SAMPLING RATE (EDIT THIS) =================
#define SAMPLE_RATE_SPS 100

// Input chop (1 = ON, better zero stability, halves the ADC speed;
//       0 = OFF, faster, slightly more offset drift)
#define CHOP_ENABLE          1

#define SERIAL_PRINT_MAX_HZ 50
#define STREAM_MAX_HZ       40
// ==============================================================

// ---- Automatic hardware settings derived from SAMPLE_RATE_SPS ----
#if CHOP_ENABLE
  #define CHOP_DIV     2
  #define MODE0_VALUE 0x10            // input chop ON
#else
  #define CHOP_DIV     1
  #define MODE0_VALUE 0x00            // input chop OFF
#endif

#define ADC_NEEDED (SAMPLE_RATE_SPS * CHOP_DIV)

                                   
                                                                       

#if ADC_NEEDED <= 5
 #define ADC_SPS 5
 #define DR_CODE 0x1
#elif ADC_NEEDED <= 10
 #define ADC_SPS 10
 #define DR_CODE 0x2
#elif ADC_NEEDED <= 20
 #define ADC_SPS 20
 #define DR_CODE 0x4
#elif ADC_NEEDED <= 50
 #define ADC_SPS 50
 #define DR_CODE 0x5
#elif ADC_NEEDED <= 60
 #define ADC_SPS 60
 #define DR_CODE 0x6
#elif ADC_NEEDED <= 100
 #define ADC_SPS 100
 #define DR_CODE 0x7
#elif ADC_NEEDED <= 400
 #define ADC_SPS 400
 #define DR_CODE 0x8
#elif ADC_NEEDED <= 1200
 #define ADC_SPS 1200
 #define DR_CODE 0x9
#elif ADC_NEEDED <= 2400
 #define ADC_SPS 2400
 #define DR_CODE 0xA
#else
 #define ADC_SPS 4800
 #define DR_CODE 0xB
 #warning "SAMPLE_RATE_SPS is above what the ADC can deliver; real rate will be lower."
#endif

#define ADC_EFF_SPS ((ADC_SPS / CHOP_DIV) < 1 ? 1 : (ADC_SPS / CHOP_DIV))

#define MODE2_VALUE ((0x5 << 4) | DR_CODE) // gain 32 + chosen data rate
#define PGA_GAIN 32.0

#if ADC_SPS > 100
 #define ADS_SPI_HZ 1000000
 #define DRDY_POLL_US 10
#else
 #define ADS_SPI_HZ 100000
 #define DRDY_POLL_US 100
#endif

#define OUTPUT_PERIOD_US (1000000UL / SAMPLE_RATE_SPS)

#define SERIAL_PRINT_EVERY (((SAMPLE_RATE_SPS / SERIAL_PRINT_MAX_HZ) < 1) ? 1 : (SAMPLE_RATE_SPS / SERIAL_PRINT_MAX_HZ))
#define STREAM_EVERY     (((SAMPLE_RATE_SPS / STREAM_MAX_HZ) < 1) ? 1 : (SAMPLE_RATE_SPS / STREAM_MAX_HZ))

// ================= DASHBOARD OUTPUT (EDIT THESE) =================
#define STREAM_WIFI     1
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"
#define SERVER_IP        "YOUR_DASHBOARD_SERVER_IP" // laptop's WiFi IPv4 (NO spaces). NOT localhost.
#define SERVER_PORT     3001
#define TCP_TIMEOUT_MS 300
#define RETRY_AFTER_FAIL_MS 3000UL
#define WIFI_RECHECK_MS 5000UL

#define STREAM_SERIAL 0
#define SERIAL_MODE_DEFAULT 0
#define HEADER_REPEAT_MS 30000UL

#define NET_AUTOSTART 1
// ==============================================================

// ---------------- ZERO BEHAVIOUR (EDIT IF NEEDED) ----------------
#define AUTOZERO_AT_BOOT_KG 5.0
#define ZERO_WARN_KG             2.0

                                     
                                                                            

// Runtime zero tracking. OFF by default (send g to turn it on).
#define AZT_ENABLE_DEFAULT 0
#define AZT_BAND_KG           0.2             // only track when |reading| < this
#define AZT_MAX_DRIFT_KG           2.0            // never move zero more than this from the set zero
#define AZT_HOLD_SAMPLES            (10 * SAMPLE_RATE_SPS) // ~10 s inside the band
#define AZT_RATE           (0.2 / SAMPLE_RATE_SPS)
#define TARE_SAVE_INTERVAL_MS 600000UL

// Readings smaller than this are shown as exactly 0
#define ZERO_DEADBAND_KG                            0.02
// ------------------------------------------------------------------

// ---------------- ADS1262 pins (default SPI bus) ----------------
#define ADS_CS 32
#define ADS_DRDY 26
#define ADS_RESET 33
#define ADS_START 25
#define SPI_SCK 18
#define SPI_MISO 19
#define SPI_MOSI 23

// ---------------- SD card pins (separate HSPI bus) ----------------
#define SD_CS           14
#define SD_SCK 2
#define SD_MISO 15
#define SD_MOSI 4

#define SD_AUTOSTART    1
#define SD_FLUSH_MS    5000UL
#define CAL_BACKUP_FILE "/cal.txt"

#define CMD_START1 0x08
#define CMD_STOP1 0x0A
#define CMD_RDATA1 0x12
#define CMD_SFOCAL1 0x19
#define CMD_RREG 0x20
#define CMD_WREG 0x40

#define REG_ID   0x00
#define REG_INTERFACE 0x02
#define REG_MODE0 0x03
#define REG_MODE2 0x05
#define REG_INPMUX 0x06

// ---------------- SET THESE TO YOUR HARDWARE ----------------
#define RATED_CAPACITY_KG 2000.0
#define SENSITIVITY_MV_V 2.0
#define EXCITATION_V                      5.0
#define ADC_VREF                      2.5
#define COMPRESSION_SIGN_DEFAULT (1)
#define DIR_VER                     2
// ------------------------------------------------------------

#define GRAVITY                9.80665
#define MAX_POINTS                20
#define CODE_VER                4    // KEEP AT 4. Changing it wipes saved calibration.

#define FILTER_RAW    ((SAMPLE_RATE_SPS * 8) / 10)
#define FILTER_SAMPLES (FILTER_RAW < 1 ? 1 : (FILTER_RAW > 64 ? 64 : FILTER_RAW))

#define SETTLE_SAMPLES (3 * ADC_EFF_SPS) // 3 s
#define AVERAGE_SAMPLES (10 * ADC_EFF_SPS) // 10 s
#define BOOT_DISCARD   (1 * ADC_EFF_SPS) // 1 s
#define BOOT_SAMPLES    (5 * ADC_EFF_SPS) // 5 s
#define ZCHK_DISCARD   (1 * ADC_EFF_SPS) // 1 s
#define ZCHK_SAMPLES    (3 * ADC_EFF_SPS) // 3 s
#define DISPLAY_RES_KG 0.01

SPISettings adsSettings(ADS_SPI_HZ, MSBFIRST, SPI_MODE1);
SPIClass sdSPI(HSPI);
Preferences prefs;

                                             
                                                                         

struct Point { float kg; int32_t net; };

Point pts[MAX_POINTS];
int nPts     = 0;
bool useInterp = false;
double slope     = 0;
double defaultSlope = 0;
double manualSlope = 0;
long tareOffset = 0;
long tareAnchor = 0;     // the zero set by the user / boot; tracking cannot stray far from it
bool tareValid = false;
int compSign = COMPRESSION_SIGN_DEFAULT;

// zero tracking state
bool       aztOn       = AZT_ENABLE_DEFAULT;
int       aztCount     = 0;
double       aztAcc      = 0;
bool       tareDirty = false;
unsigned long lastTareSave = 0;

double tabKg[MAX_POINTS + 1];
double tabNet[MAX_POINTS + 1];
int tabN = 0;

long filterBuf[FILTER_SAMPLES];
int filterIndex = 0, filterCount = 0;

// ---------------- SD logging state ----------------
bool           sdOK       = false;
bool           logging = false;
File          logFile;
String          logName = "";
String          lastLogName = "";
unsigned long logStartMs = 0;
unsigned long lastFlushMs = 0;
unsigned long logRows = 0;

// ---------------- Serial number + time + resampling ----------------
unsigned long sampleNo = 0;
unsigned long timeZeroUs = 0;
unsigned long nextOutUs = 0;
double            accSum      = 0;
int           accCount = 0;
unsigned long rateCount = 0;
unsigned long rateStartMs = 0;
unsigned long measuredSps = 0;

// ---------------- Network state ----------------
bool           netEnabled = false;
unsigned long lastSendMs = 0;
unsigned long lastWifiChk = 0;
unsigned long retryAtMs = 0;
unsigned long sentOK            = 0;
unsigned long sentFail = 0;
unsigned long lastHeaderMs = 0;
int           serialMode = SERIAL_MODE_DEFAULT;
WiFiClient tcp;

// ---------------- ADS1262 low level ----------------
void sendCommand(uint8_t c)
{
  SPI.beginTransaction(adsSettings);
  digitalWrite(ADS_CS, LOW);
  SPI.transfer(c);
  digitalWrite(ADS_CS, HIGH);
  SPI.endTransaction();
  delayMicroseconds(20);
}

uint8_t readRegister(uint8_t a)
{

                                             
                                                                       
    SPI.beginTransaction(adsSettings);
    digitalWrite(ADS_CS, LOW);
    SPI.transfer(CMD_RREG | (a & 0x1F));
    SPI.transfer(0x00);
    uint8_t v = SPI.transfer(0x00);
    digitalWrite(ADS_CS, HIGH);
    SPI.endTransaction();
    return v;
}

void writeRegister(uint8_t a, uint8_t v)
{
  SPI.beginTransaction(adsSettings);
  digitalWrite(ADS_CS, LOW);
  SPI.transfer(CMD_WREG | (a & 0x1F));
  SPI.transfer(0x00);
  SPI.transfer(v);
  digitalWrite(ADS_CS, HIGH);
  SPI.endTransaction();
  delayMicroseconds(20);
}

int32_t readADC1()
{
  SPI.beginTransaction(adsSettings);
  digitalWrite(ADS_CS, LOW);
  SPI.transfer(CMD_RDATA1);
  delayMicroseconds(10);
  uint32_t raw = 0;
  for (int i = 0; i < 4; i++) raw = (raw << 8) | SPI.transfer(0x00);
  digitalWrite(ADS_CS, HIGH);
  SPI.endTransaction();
  return (int32_t)raw;
}

bool waitForDRDY(unsigned long timeoutMs)
{
  unsigned long t0 = millis();
  while (digitalRead(ADS_DRDY) != LOW)
  {
    if (millis() - t0 >= timeoutMs) return false;
    delayMicroseconds(DRDY_POLL_US);
  }
  return true;
}

bool readStats(int samples, double &mean, double &sd, double &drift)
{
  double m = 0, s = 0, sum1 = 0, sum2 = 0;
  int h = samples / 2;
  for (int i = 1; i <= samples; i++)
  {
    if (!waitForDRDY(1000)) { Serial.println("ERROR: DRDY timeout."); return false; }
    double x = readADC1();
    double d = x - m;
    m += d / i;
    s += d * (x - m);
    if (i <= h) sum1 += x; else sum2 += x;
  }
  mean = m;
  sd = (samples > 1) ? sqrt(s / (samples - 1)) : 0;
  drift = (h > 0) ? (sum2 / (samples - h) - sum1 / h) : 0;
  return true;
}

bool discardSamples(int n)
{
  for (int i = 0; i < n; i++)
  {
    if (!waitForDRDY(1000)) { Serial.println("ERROR: DRDY timeout."); return false; }
    readADC1();
  }

                                     
                                                                            
    return true;
}

// ---------------- Filter ----------------
void filterReset() { filterIndex = 0; filterCount = 0; }

long filterUpdate(long v)
{
  filterBuf[filterIndex] = v;
  filterIndex = (filterIndex + 1) % FILTER_SAMPLES;
  if (filterCount < FILTER_SAMPLES) filterCount++;
  int64_t sum = 0;
  for (int i = 0; i < filterCount; i++) sum += filterBuf[i];
  return (long)(sum / filterCount);
}

// =====================================================
// Dashboard streaming (CSV line: Time_s,Force_N,Weight_g)
// =====================================================
const char CSV_HEADER[] = "Time_s,Force_N,Weight_g";

bool connectWiFi(unsigned long timeoutMs)
{
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

    Serial.print("WiFi: connecting to "); Serial.print(WIFI_SSID);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs)
    {
      delay(300);
      Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED)
    {
      Serial.print("WiFi: connected. ESP32 IP = "); Serial.println(WiFi.localIP());
      Serial.print("Streaming target = tcp://");
      Serial.print(SERVER_IP); Serial.print(":"); Serial.println(SERVER_PORT);
      return true;
    }
    Serial.println("WiFi: NOT connected (will keep retrying in background).");
    return false;
}

void wifiMaintain()
{
  if (!STREAM_WIFI) return;
  if (millis() - lastWifiChk < WIFI_RECHECK_MS) return;
  lastWifiChk = millis();
  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("WiFi: lost connection, reconnecting...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
}

bool tcpEnsure()
{
  if (tcp.connected()) return true;
  if (WiFi.status() != WL_CONNECTED) return false;
  if (millis() < retryAtMs) return false;

    tcp.stop();
    if (tcp.connect(SERVER_IP, SERVER_PORT, TCP_TIMEOUT_MS))
    {
      tcp.setNoDelay(true);
      tcp.println(CSV_HEADER);

                                      
                                                                             
     Serial.println("NET: connected to dashboard TCP ingest.");
     return true;
    }
    sentFail++;
    retryAtMs = millis() + RETRY_AFTER_FAIL_MS;
    Serial.println("NET: dashboard not reachable (is 'npm start' running? IP / firewall port 3001?). Retrying...");
    return false;
}

void streamSample(double newton, double kg)
{
  if (!netEnabled) return;

    char line[48];
    int len = snprintf(line, sizeof(line), "%.3f,%.2f,%.1f\n",
                millis() / 1000.0, newton, kg * 1000.0); // Time_s, Force_N, Weight_g
    if (len <= 0) return;

#if STREAM_SERIAL
 if (serialMode != 0)
 {
   if (millis() - lastHeaderMs >= HEADER_REPEAT_MS)
   {
     Serial.println(CSV_HEADER);
     lastHeaderMs = millis();
   }
   Serial.write((const uint8_t*)line, len);
 }
#endif

#if STREAM_WIFI
  if (tcpEnsure())
  {
    size_t w = tcp.write((const uint8_t*)line, len);
    if (w != (size_t)len)
    {
      sentFail++;
      tcp.stop();
      retryAtMs = millis() + RETRY_AFTER_FAIL_MS;
    }
    else sentOK++;
  }
#endif
}

// =====================================================
// SD card logging
// =====================================================
bool initSD()
{
  sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, sdSPI, 4000000))
  {
    Serial.println("SD: card not found / init failed. Logging disabled.");
    sdOK = false;
    return false;
  }
  uint8_t type = SD.cardType();
  if (type == CARD_NONE)
  {
    Serial.println("SD: no card attached. Logging disabled.");
    sdOK = false;
    return false;
  }
  Serial.print("SD: card OK, size = ");
  Serial.print((uint32_t)(SD.cardSize() / (1024ULL * 1024ULL)));
  Serial.println(" MB");
  sdOK = true;
  return true;
}

bool startLogging()

                                      
                                                                           
{
    if (!sdOK && !initSD()) return false;
    if (logging) return true;

    uint32_t n = prefs.getUInt("logno", 0);
    char name[24];
    do
    {
      n++;
      snprintf(name, sizeof(name), "/log_%04u.csv", (unsigned)n);
    } while (SD.exists(name) && n < 9999);
    prefs.putUInt("logno", n);

    logFile = SD.open(name, FILE_WRITE);
    if (!logFile)
    {
      Serial.println("SD: cannot create file. Logging disabled.");
      sdOK = false;
      return false;
    }

    logFile.println("serial_no,time_s,raw,net_counts,weight_kg,force_N");
    logFile.flush();

    logName = String(name);
    lastLogName = logName;
    logStartMs = millis();
    timeZeroUs = micros();
    sampleNo = 0;
    nextOutUs = micros() + OUTPUT_PERIOD_US;
    accSum    = 0;
    accCount = 0;
    lastFlushMs = millis();
    logRows = 0;
    logging = true;

    Serial.print("SD: recording to "); Serial.println(logName);
    return true;
}

void stopLogging()
{
  if (!logging) return;
  logFile.flush();
  logFile.close();
  logging = false;
  Serial.print("SD: recording stopped. File = "); Serial.print(logName);
  Serial.print(" rows = "); Serial.println(logRows);
}

void logSample(unsigned long no, unsigned long tUs, long raw, long net, double kg, double newton)
{
  if (!logging) return;

    char buf[112];
    int len = snprintf(buf, sizeof(buf), "%lu,%.4f,%ld,%ld,%.2f,%.2f\n",
                no, (tUs - timeZeroUs) / 1000000.0, raw, net, kg, newton);
    size_t w = logFile.write((const uint8_t*)buf, len);
    if (w != (size_t)len)
    {
      Serial.println("SD: WRITE ERROR (card removed or full). Recording stopped.");
      logFile.close();
      logging = false;
      sdOK = false;
      return;
    }
    logRows++;

    if (millis() - lastFlushMs >= SD_FLUSH_MS)
    {
      logFile.flush();
      lastFlushMs = millis();

                                      
                                                                                   
    }
}

void dumpLastLog()
{
  if (!sdOK) { Serial.println("SD: not available."); return; }
  if (lastLogName.length() == 0) { Serial.println("SD: no log file recorded yet."); return; }

    bool wasLogging = logging;
    if (wasLogging) stopLogging();

    File f = SD.open(lastLogName.c_str(), FILE_READ);
    if (!f) { Serial.println("SD: cannot open file."); return; }

    Serial.print("----- "); Serial.print(lastLogName); Serial.println(" -----");
    while (f.available()) Serial.write(f.read());
    f.close();
    Serial.println("----- end of file -----");

    if (wasLogging) Serial.println("Send r to start a new recording.");
}

void listFiles()
{
  if (!sdOK) { Serial.println("SD: not available."); return; }
  File root = SD.open("/");
  if (!root) { Serial.println("SD: cannot open root."); return; }
  Serial.println("Files on SD card:");
  File f = root.openNextFile();
  while (f)
  {
    if (!f.isDirectory())
    {
      Serial.print(" "); Serial.print(f.name());
      Serial.print(" "); Serial.print((unsigned long)f.size()); Serial.println(" bytes");
    }
    f = root.openNextFile();
  }
  root.close();
}

// ---------------- Calibration math ----------------
void computeDefaultSlope()
{
  double fsFraction = (SENSITIVITY_MV_V / 1000.0) * EXCITATION_V * PGA_GAIN / ADC_VREF;
  defaultSlope = (fsFraction * 2147483648.0) / RATED_CAPACITY_KG;
}

double impliedMvV(double countsPerKg)
{
  double countsFS = countsPerKg * RATED_CAPACITY_KG;
  double volts = countsFS / 2147483648.0 * ADC_VREF / PGA_GAIN;
  return volts / EXCITATION_V * 1000.0;
}

void printSanity(double countsPerKg)
{
  double mv = impliedMvV(countsPerKg);
  Serial.print("Implied full-scale output = "); Serial.print(mv, 3);
  Serial.print(" mV/V (cell rating = "); Serial.print(SENSITIVITY_MV_V, 2); Serial.println(" mV/V)");
  if (mv < SENSITIVITY_MV_V * 0.7 || mv > SENSITIVITY_MV_V * 1.3)
  {
    Serial.println("WARNING: differs >30% from the rating. Check: weight value typed,");
    Serial.println(" EXCITATION_V (measure it), cell capacity/mV/V, wiring, load path.");
  }
}

void sortPoints()
{
  for (int i = 1; i < nPts; i++)
  {
    Point k = pts[i];

                                        
                                                                           
        int j = i - 1;
        while (j >= 0 && pts[j].kg > k.kg) { pts[j + 1] = pts[j]; j--; }
        pts[j + 1] = k;
    }
}

void recompute()
{
  double sxy = 0, sxx = 0;
  for (int i = 0; i < nPts; i++)
  {
    sxy += (double)pts[i].kg * pts[i].net;
    sxx += (double)pts[i].kg * pts[i].kg;
  }
  slope = (sxx > 0) ? sxy / sxx : 0;

    tabN = 0;
    tabKg[tabN] = 0; tabNet[tabN] = 0; tabN++;
    for (int i = 0; i < nPts; i++)
    {
      tabKg[tabN] = pts[i].kg;
      tabNet[tabN] = pts[i].net;
      tabN++;
    }
}

double activeSlope()
{
  if (nPts > 0 && slope != 0) return slope;
  if (manualSlope > 0)      return manualSlope;
  return defaultSlope;
}

const char* slopeSource()
{
  if (nPts > 0 && slope != 0) return "calibrated (points)";
  if (manualSlope > 0)      return "manual (s command)";
  return "default theoretical - NOT CALIBRATED";
}

double countsToKg(long net)
{
  double s = activeSlope();
  if (s == 0) return 0;

    if (nPts == 0 || !useInterp || tabN < 2)
      return (double)net / s;

    int seg = 0;
    while (seg < tabN - 2 && net > tabNet[seg + 1]) seg++;
    double dn = tabNet[seg + 1] - tabNet[seg];
    if (dn == 0) return (double)net / s;
    return tabKg[seg] + (net - tabNet[seg]) * (tabKg[seg + 1] - tabKg[seg]) / dn;
}

// =====================================================
// Permanent storage: flash (Preferences) + SD backup
// =====================================================
void calBackupSave()
{
  if (!sdOK) return;
  SD.remove(CAL_BACKUP_FILE);
  File f = SD.open(CAL_BACKUP_FILE, FILE_WRITE);
  if (!f) return;
  f.println("AEROCAL1");
  f.print("dirV="); f.println(DIR_VER);
  f.print("sign="); f.println(compSign);
  f.print("mslope="); f.println(manualSlope, 4);
  f.print("tare="); f.println(tareOffset);
  f.print("tareOK="); f.println(tareValid ? 1 : 0);
  f.print("interp="); f.println(useInterp ? 1 : 0);
  for (int i = 0; i < nPts; i++)

                                             
                                                                                    
    {
      f.print("pt="); f.print(pts[i].kg, 4); f.print(","); f.println(pts[i].net);
    }
    f.close();
}

void saveTare()
{
  prefs.putLong("tare", tareOffset);
  prefs.putBool("tareOK", tareValid);
  tareDirty = false;
  lastTareSave = millis();
  calBackupSave();
}

void savePoints()
{
  prefs.putUInt("n", nPts);
  if (nPts > 0) prefs.putBytes("pts", pts, sizeof(Point) * nPts);
  prefs.putBool("interpV3", useInterp);
  prefs.putInt("sign", compSign);
  prefs.putDouble("mslope", manualSlope);
  prefs.putInt("dirV", DIR_VER);
  prefs.putInt("ver", CODE_VER);
  calBackupSave();
}

void loadPoints()
{
  int ver = prefs.getInt("ver", 0);

    if (ver != CODE_VER)
    {
      Serial.println("No valid saved calibration in flash (first run / flash erased).");
      nPts = 0; manualSlope = 0; useInterp = false;
      compSign = COMPRESSION_SIGN_DEFAULT;
      tareOffset = 0; tareValid = false;
      savePoints();
      saveTare();
    }
    else
    {
      nPts = prefs.getUInt("n", 0);
      if (nPts > MAX_POINTS) nPts = 0;
      if (nPts > 0) prefs.getBytes("pts", pts, sizeof(Point) * nPts);
      useInterp = prefs.getBool("interpV3", false);
      manualSlope = prefs.getDouble("mslope", 0);
      compSign = prefs.getInt("sign", COMPRESSION_SIGN_DEFAULT);
      if (compSign != 1 && compSign != -1) compSign = COMPRESSION_SIGN_DEFAULT;
      tareOffset = prefs.getLong("tare", 0);
      tareValid = prefs.getBool("tareOK", false);

        if (prefs.getInt("dirV", 1) != DIR_VER)
        {
          compSign = -compSign;
          prefs.putInt("sign", compSign);
          prefs.putInt("dirV", DIR_VER);
          Serial.println("DIRECTION: polarity reversed ONCE (compression = +, tension = -). Calibration factor kept.");
        }
    }
    tareAnchor = tareOffset;
    recompute();
}

bool calRestoreFromSD()
{
  if (!sdOK || !SD.exists(CAL_BACKUP_FILE)) return false;
  File f = SD.open(CAL_BACKUP_FILE, FILE_READ);
  if (!f) return false;

    Point tmp[MAX_POINTS];
    int cnt = 0, sg = compSign, dv = 1;

                                          
                                                                                
    double ms = 0;
    long tr = 0;
    bool tv = false, ip = false, header = false;

    while (f.available())
    {
      String l = f.readStringUntil('\n');
      l.trim();
      if      (l == "AEROCAL1")       header = true;
      else if (l.startsWith("dirV=")) dv = l.substring(5).toInt();
      else if (l.startsWith("sign=")) sg = l.substring(5).toInt();
      else if (l.startsWith("mslope=")) ms = l.substring(7).toDouble();
      else if (l.startsWith("tare=")) tr = l.substring(5).toInt();
      else if (l.startsWith("tareOK=")) tv = (l.substring(7).toInt() == 1);
      else if (l.startsWith("interp=")) ip = (l.substring(7).toInt() == 1);
      else if (l.startsWith("pt="))
      {
        int c = l.indexOf(',');
        if (c > 3 && cnt < MAX_POINTS)
        {
          tmp[cnt].kg = l.substring(3, c).toFloat();
          tmp[cnt].net = (int32_t)l.substring(c + 1).toInt();
          if (tmp[cnt].kg > 0) cnt++;
        }
      }
    }
    f.close();

    if (!header || (cnt == 0 && ms <= 0)) return false;
    if (sg != 1 && sg != -1) return false;

    if (dv != DIR_VER) sg = -sg;

    nPts = cnt;
    for (int i = 0; i < cnt; i++) pts[i] = tmp[i];
    manualSlope = ms;
    compSign = sg;
    useInterp = ip;
    tareOffset = tr;
    tareAnchor = tr;
    tareValid = tv;
    sortPoints();
    recompute();
    savePoints();
    saveTare();
    Serial.print("CAL: restored from SD card backup ("); Serial.print(cnt); Serial.println(" points).");
    return true;
}

// ---------------- Report ----------------
void printReport()
{
  Serial.println();
  Serial.println("---------------- CALIBRATION REPORT ----------------");
  Serial.print("Factor in use = "); Serial.print(activeSlope(), 2);
  Serial.print(" counts/kg ["); Serial.print(slopeSource()); Serial.println("]");

    if (nPts == 0)
    {
      Serial.println("No points. Send c for guided calibration.");
      Serial.println("----------------------------------------------------");
      return;
    }

    Serial.print("Points: "); Serial.print(nPts);
    Serial.print(" Mode: "); Serial.println(useInterp ? "interpolation" : "straight-line fit");
    Serial.println(" # Applied(kg) Net(counts) counts/kg Shown(kg) Err(kg)");

    for (int i = 0; i < nPts; i++)
    {
      double shown = countsToKg(pts[i].net);
      Serial.print(i + 1);            Serial.print("              ");

                                            
                                                                               
     Serial.print(pts[i].kg, 2);            Serial.print("       ");
     Serial.print(pts[i].net);              Serial.print("      ");
     Serial.print((double)pts[i].net / pts[i].kg, 2); Serial.print("   ");
     Serial.print(shown, 2);                  Serial.print("     ");
     Serial.println(shown - pts[i].kg, 2);
    }
    printSanity(activeSlope());
    Serial.println("(counts/kg should be nearly equal on every row)");
    Serial.println("----------------------------------------------------");
    Serial.println();
}

// ---------------- Tare (saved) ----------------
void doTare()
{
  Serial.println();
  Serial.println("Taring... stand/cell must be EMPTY, keep still.");

    double m, sd, dr;
    if (!discardSamples(SETTLE_SAMPLES)) return;
    if (!readStats(AVERAGE_SAMPLES, m, sd, dr)) return;

    tareOffset = (long)m;
    tareAnchor = tareOffset;
    tareValid = true;
    saveTare();
    filterReset();
    aztCount = 0;
    aztAcc = 0;

    Serial.print("Tare offset = "); Serial.print(tareOffset);
    Serial.print(" noise = "); Serial.print(sd, 1);
    Serial.print(" drift = "); Serial.print(dr, 1);
    Serial.println(" counts");
    if (fabs(dr) > 2 * sd + 20)
      Serial.println("WARNING: reading was still drifting. Wait, then tare again (t).");
    Serial.println("Tare done and SAVED.\n");
}

double zeroCheck()
{
  double m, sd, dr;
  if (!discardSamples(ZCHK_DISCARD)) return 0;
  if (!readStats(ZCHK_SAMPLES, m, sd, dr)) return 0;

    double s = activeSlope();
    double shiftKg = (s != 0) ? compSign * (m - (double)tareOffset) / s : 0;

    Serial.print("Zero shift vs saved tare = "); Serial.print(shiftKg, 2);
    Serial.print(" kg noise = "); Serial.print(sd, 1); Serial.println(" counts");
    if (fabs(shiftKg) > ZERO_WARN_KG)
      Serial.println("WARNING: zero has moved. With the stand EMPTY, send t to re-zero.");
    else
      Serial.println("Zero OK.");
    return shiftKg;
}

void directionCheck()
{
  Serial.println();
  Serial.println("DIRECTION CHECK: apply a COMPRESSION load (push the cell), keep still (~4 s)...");

    double m, sd, dr;
    if (!discardSamples(ZCHK_DISCARD)) return;
    if (!readStats(ZCHK_SAMPLES, m, sd, dr)) return;

    double net = compSign * (m - (double)tareOffset);
    double kg = countsToKg((long)net);
    double thr = 6.0 * sd;
    if (thr < 500.0) thr = 500.0;

    Serial.print("Reads "); Serial.print(kg, 2);

                                        
                                                                               
    Serial.print(" kg (net counts = "); Serial.print(net, 0); Serial.println(")");

    if (fabs(net) < thr)
      Serial.println("No clear load detected. Apply a bigger COMPRESSION load and try again.");
    else if (net > 0)
      Serial.println("OK: COMPRESSION reads POSITIVE (+). Tension will read NEGATIVE (-).");
    else
    {
      Serial.println("WRONG DIRECTION: this load reads NEGATIVE.");
      Serial.println(" If you applied COMPRESSION: send v, then c to recalibrate.");
      Serial.println(" If you applied TENSION (pull): the direction is already correct.");
    }
    Serial.println();
}

void bootZero()
{
  if (!tareValid)
  {
    Serial.println("No saved zero -> taring now (stand must be EMPTY).");
    doTare();
    return;
  }

    double m, sd, dr;
    if (!discardSamples(BOOT_DISCARD)) return;
    if (!readStats(BOOT_SAMPLES, m, sd, dr)) return;

    double s = activeSlope();
    double shiftKg = (s != 0) ? compSign * (m - (double)tareOffset) / s : 0;

    if (fabs(shiftKg) <= AUTOZERO_AT_BOOT_KG)
    {
      tareOffset = (long)m;
      tareAnchor = tareOffset;
      saveTare();
      filterReset();
      Serial.print("Zero re-captured at boot (drift since last time = ");
      Serial.print(shiftKg, 3); Serial.println(" kg). Reading is now 0.");
    }
    else
    {
      Serial.print("WARNING: cell reads "); Serial.print(shiftKg, 2);
      Serial.println(" kg away from the saved zero.");
      Serial.println(" Assuming something is on the stand -> SAVED zero kept.");
      Serial.println(" If the stand is actually EMPTY, send t to re-zero.");
    }
}

// Runtime zero tracking: follows slow drift while the reading sits near zero.
// It can never move the zero further than AZT_MAX_DRIFT_KG from the zero that
// was set by the user (t) or at boot, so it cannot swallow a real load.
void zeroTrack(long filtered, double kgRaw)
{
  if (aztOn)
  {
    if (fabs(kgRaw) < AZT_BAND_KG)
    {
      if (aztCount < AZT_HOLD_SAMPLES) aztCount++;
      else
      {
        aztAcc += (double)(filtered - tareOffset) * AZT_RATE;
        if (fabs(aztAcc) >= 1.0)
        {
          long delta = (long)aztAcc;
          aztAcc -= delta;
          double maxCounts = AZT_MAX_DRIFT_KG * activeSlope();
          if (fabs((double)(tareOffset + delta - tareAnchor)) <= maxCounts)
          {
            tareOffset += delta;
            tareDirty = true;
          }

                                       
                                                                               
             }
         }
        }
        else { aztCount = 0; aztAcc = 0; }
    }

    if (tareDirty && (millis() - lastTareSave >= TARE_SAVE_INTERVAL_MS))
      saveTare();
}

bool measureLoad(double &net)
{
  double m, sd, dr;
  if (!discardSamples(SETTLE_SAMPLES)) return false;
  if (!readStats(AVERAGE_SAMPLES, m, sd, dr)) return false;

    net = compSign * (m - (double)tareOffset);

    Serial.print("Net counts = "); Serial.print(net, 0);
    Serial.print(" noise = "); Serial.print(sd, 1);
    Serial.print(" drift = "); Serial.println(dr, 1);
    if (fabs(dr) > 2 * sd + 20)
      Serial.println("WARNING: load was still settling/moving - result may be inaccurate.");
    return true;
}

double consistencyDeviation(float kg, double net)
{
  double ref = 0; int cnt = 0;
  for (int i = 0; i < nPts; i++)
    if (fabs(pts[i].kg - kg) > 0.001) { ref += (double)pts[i].net / pts[i].kg; cnt++; }
  if (cnt == 0) return -1;
  ref /= cnt;
  return fabs((double)net / kg - ref) / ref * 100.0;
}

void storePoint(float kg, long net)
{
  int idx = -1;
  for (int i = 0; i < nPts; i++)
    if (fabs(pts[i].kg - kg) < 0.001) idx = i;
  if (idx < 0) idx = nPts++;
  pts[idx].kg = kg;
  pts[idx].net = (int32_t)net;

    sortPoints();
    recompute();
    savePoints();
    filterReset();
}

bool doAddPoint(float kg, bool askIfBad)
{
  if (nPts >= MAX_POINTS) { Serial.println("Point table full. Use d<n> or x."); return false; }

    Serial.print("\nMeasuring "); Serial.print(kg, 2);
    Serial.println(" kg COMPRESSION load ... keep load still (~13 s)");

    double net;
    if (!measureLoad(net)) return false;

    if (net < 1000)
    {
      Serial.println("ERROR: no POSITIVE (compression) change from tare. Check load/wiring.");
      Serial.println("   Calibration needs a COMPRESSIVE load (cell pushed).");
      Serial.println("   If you ARE compressing the cell, send v to flip direction.");
      Serial.println("   Not saved.");
      return false;
    }

    Serial.print("counts/kg = "); Serial.println(net / kg, 2);
    printSanity(net / kg);

                                             
                                                                                  

    double dev = consistencyDeviation(kg, net);
    if (dev > 3.0)
    {
      Serial.print("WARNING: "); Serial.print(dev, 1);
      Serial.println(" % different from your other points.");
      if (askIfBad)
      {
        Serial.println("Save it anyway? Send y or n");
        while (true)
        {
          if (Serial.available())
          {
            String r = Serial.readStringUntil('\n'); r.trim(); r.toLowerCase();
            if (r == "y") break;
            if (r == "n") { Serial.println("Point discarded."); return false; }
            Serial.println("Send y or n");
          }
          delay(10);
        }
      }
    }

    storePoint(kg, (long)net);
    Serial.println("Point saved.");
    return true;
}

void doCheck(float kg)
{
  Serial.println("\nChecking... keep load still (~13 s)");
  double net;
  if (!measureLoad(net)) return;
  double shown = countsToKg((long)net);
  Serial.print("Reads now = "); Serial.print(shown, 2);
  Serial.println(shown > 0 ? " kg (compression, +)" : shown < 0 ? " kg (tension, -)" : " kg");
  if (kg != 0)
  {
    Serial.print("Known = "); Serial.print(kg, 2);
    Serial.print(" kg Error = "); Serial.print(shown - kg, 2);
    Serial.print(" kg ("); Serial.print((shown - kg) / fabs(kg) * 100.0, 2); Serial.println(" %)");
    Serial.print("counts/kg for this load = "); Serial.println(net / kg, 2);
  }
  Serial.println();
  filterReset();
}

// ---------------- Guided calibration ----------------
String waitLine()
{
  while (true)
  {
    if (Serial.available())
    {
      String s = Serial.readStringUntil('\n');
      s.trim();
      return s;
    }
    delay(10);
  }
}

void guidedCalibration()
{
  Serial.println("\n========== GUIDED CALIBRATION (do this ONCE) ==========");
  Serial.println("Old calibration will be replaced when you save the first point.");
  Serial.println("Do this with the cell mounted exactly as you will use it");
  Serial.println("(or on the bench with the same bolts/adapters, then send t on the stand).");
  Serial.println("Use COMPRESSIVE loads (cell pushed) = positive.");
  Serial.println("Tension will then read negative automatically.");
  Serial.println("STEP 1: Remove ALL load (stand EMPTY). Send Enter when ready.");
  waitLine();

                                           
                                                                               

    nPts = 0; manualSlope = 0; recompute();
    doTare();

    Serial.println("STEP 2: Apply a KNOWN COMPRESSION force along the cell axis, let it settle ~10 s,");
    Serial.println("   then type its value in kg (e.g. 20) and send.");
    Serial.println("   Use a heavy weight (ideally 50%+ of what you will measure).");
    Serial.println("   Repeat with a DIFFERENT weight. Type 'done' to finish.");

    while (true)
    {
      Serial.print("\nWeight in kg (or done): ");
      String s = waitLine();
      s.toLowerCase();

        if (s == "done")
        {
          if (nPts >= 1) break;
          Serial.println("Need at least 1 point.");
          continue;
        }
        float kg = s.toFloat();
        if (kg <= 0) { Serial.println("Enter a positive number in kg, e.g. 20"); continue; }
        doAddPoint(kg, true);
    }

    Serial.println("\nCalibration finished and SAVED (flash + SD backup).");
    if (nPts == 1) Serial.println("Tip: a second point at a different weight improves accuracy.");
    printReport();
    Serial.println("NEXT: remove the load, stand EMPTY, send t to save the final zero.");
    Serial.println("Verify with k<kg> using a weight you did not calibrate with.");
}

void printInfo()
{
  Serial.println();
  Serial.print("Output rate = "); Serial.print(SAMPLE_RATE_SPS);
  Serial.print(" SPS requested, measured "); Serial.print(measuredSps); Serial.println(" SPS");
  Serial.print("ADC setting = "); Serial.print(ADC_SPS);
  Serial.print(" SPS, chop "); Serial.print(CHOP_ENABLE ? "ON" : "OFF");
  Serial.print(" (about "); Serial.print(ADC_EFF_SPS); Serial.println(" conversions/s)");
  Serial.print("Serial print every "); Serial.print(SERIAL_PRINT_EVERY);
  Serial.print(" samples, dashboard every "); Serial.print(STREAM_EVERY); Serial.println(" samples");
  Serial.print("Tare offset = "); Serial.print(tareOffset);
  Serial.println(tareValid ? " (saved)" : " (NOT SET - send t with stand empty)");
  Serial.print("Points      = "); Serial.println(nPts);
  Serial.print("Factor used = "); Serial.print(activeSlope(), 4);
  Serial.print(" counts/kg ["); Serial.print(slopeSource()); Serial.println("]");
  Serial.print("Default (theoretical) = "); Serial.println(defaultSlope, 2);
  Serial.print("Mode         = "); Serial.println(useInterp ? "interpolation" : "straight-line fit");
  Serial.print("Direction = "); Serial.print(compSign);
  Serial.println(compSign < 0 ? " (raw counts DEcrease on compression)" : " (raw counts INcrease on compression)");
  Serial.println("Convention = COMPRESSION = positive (+), TENSION = negative (-) [send e to verify]");
  Serial.print("Zero track = "); Serial.println(aztOn ? "ON" : "OFF");
  Serial.print("SD card = "); Serial.println(sdOK ? "OK" : "not available");
  Serial.print("Cal backup = ");
  Serial.println((sdOK && SD.exists(CAL_BACKUP_FILE)) ? "present on SD (/cal.txt)" : "none");
  Serial.print("Recording = "); Serial.println(logging ? logName : String("OFF"));
  Serial.print("WiFi        = ");
  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.print("connected, ESP32 IP "); Serial.print(WiFi.localIP());
    Serial.print(", RSSI "); Serial.print(WiFi.RSSI()); Serial.println(" dBm");
  }
  else Serial.println("NOT connected");
  Serial.print("Streaming = "); Serial.println(netEnabled ? "ON" : "OFF");
  Serial.print("Serial out = ");
  Serial.println(serialMode == 0 ? "readable only (Serial Monitor)" :
            serialMode == 1 ? "dashboard CSV only" : "readable + dashboard CSV");
  Serial.print("Output       = ");
  Serial.print(STREAM_SERIAL ? "USB serial CSV " : "");
  if (STREAM_WIFI) { Serial.print("WiFi TCP -> "); Serial.print(SERVER_IP); Serial.print(":"); Serial.print(SERVER_PORT); }

                                         
                                                                             
    Serial.println();
    if (STREAM_WIFI) { Serial.print("TCP sent OK / fail = "); Serial.print(sentOK); Serial.print(" / "); Serial.println(sentFail); }
    Serial.print("MODE0 = 0x"); Serial.print(readRegister(REG_MODE0), HEX);
    Serial.print(" MODE2 = 0x"); Serial.println(readRegister(REG_MODE2), HEX);
    Serial.println();
}

// ---------------- Serial commands ----------------
void handleSerial()
{
  if (!Serial.available()) return;

    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) return;

    char cmd = line.charAt(0);
    float val = line.substring(1).toFloat();

    if     (cmd == 'c') guidedCalibration();
    else if (cmd == 'e') directionCheck();
    else if (cmd == 't') doTare();
    else if (cmd == 'z') zeroCheck();
    else if (cmd == 'g')
    {
      aztOn = !aztOn; aztCount = 0; aztAcc = 0;
      Serial.print("Zero tracking: "); Serial.println(aztOn ? "ON" : "OFF");
    }
    else if (cmd == 'v')
    {
      compSign = -compSign;
      nPts = 0; manualSlope = 0; recompute(); savePoints(); filterReset();
      Serial.print("Direction flipped. Sign = "); Serial.println(compSign);
      Serial.println("Calibration points cleared (they depended on direction). Send c to recalibrate.");
      Serial.println("Remember: COMPRESSION must read POSITIVE. Check with e.");
    }
    else if (cmd == 'a')
    {
      if (val <= 0) Serial.println("Enter load in kg after a, e.g. a20");
      else { if (doAddPoint(val, false)) printReport(); }
    }
    else if (cmd == 'k') doCheck(val);
    else if (cmd == 's')
    {
      if (val <= 0) Serial.println("Enter factor in counts/kg, e.g. s135000");
      else
      {
        manualSlope = val; nPts = 0; recompute(); savePoints();
        Serial.print("Manual factor = "); Serial.print(manualSlope, 2);
        Serial.println(" counts/kg (points cleared)");
        printSanity(manualSlope);
      }
    }
    else if (cmd == 'l') printReport();
    else if (cmd == 'd')
    {
      int n = (int)val;
      if (n < 1 || n > nPts) Serial.println("Invalid point number. Use l to list.");
      else
      {
        for (int i = n - 1; i < nPts - 1; i++) pts[i] = pts[i + 1];
        nPts--; recompute(); savePoints();
        Serial.println("Point deleted.");
        printReport();
      }
    }
    else if (cmd == 'x')
    {
      nPts = 0; manualSlope = 0; recompute(); savePoints();
      Serial.println("All calibration cleared.");
    }
    else if (cmd == 'i')

                                          
                                                                          
 {
     useInterp = !useInterp; savePoints();
     Serial.print("Mode: ");
     Serial.println(useInterp ? "interpolation" : "straight-line fit");
  }
  else if (cmd == 'p') printInfo();
  else if (cmd == 'r')
  {
    if (logging) stopLogging();
    else startLogging();
  }
  else if (cmd == 'w') dumpLastLog();
  else if (cmd == 'f') listFiles();
  else if (cmd == 'm')
  {
#if !STREAM_SERIAL
    Serial.println("m: only used when STREAM_SERIAL = 1 (USB mode).");
#else
    serialMode = (serialMode + 1) % 3;
    Serial.print("Serial output: ");
    Serial.println(serialMode == 0 ? "readable only (Serial Monitor)" :
              serialMode == 1 ? "dashboard CSV only" : "readable + dashboard CSV");
    if (serialMode != 0) { Serial.println(CSV_HEADER); lastHeaderMs = millis(); }
#endif
  }
  else if (cmd == 'n')
  {
    netEnabled = !netEnabled;
    retryAtMs = 0;
    Serial.print("Live streaming: "); Serial.println(netEnabled ? "ON" : "OFF");
  }
}

// ---------------- Setup ----------------
void setup()
{
  Serial.begin(115200);
  delay(1000);

 Serial.println("\n====================================");
 Serial.println(" ADS1262 2 TON LOAD CELL + SD + WIFI");
 Serial.println("====================================");
 Serial.print("Requested rate: "); Serial.print(SAMPLE_RATE_SPS);
 Serial.print(" SPS (ADC runs at "); Serial.print(ADC_SPS); Serial.println(" SPS)");
 Serial.println("Sign convention: COMPRESSION = + TENSION = -");

 computeDefaultSlope();

 prefs.begin("loadcell", false);
 loadPoints();

 pinMode(ADS_CS, OUTPUT);
 pinMode(ADS_RESET, OUTPUT);
 pinMode(ADS_START, OUTPUT);
 pinMode(ADS_DRDY, INPUT);

 digitalWrite(ADS_CS, HIGH);
 digitalWrite(ADS_START, LOW);
 digitalWrite(ADS_RESET, HIGH);

 pinMode(SD_CS, OUTPUT);
 digitalWrite(SD_CS, HIGH);

 SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI, ADS_CS);

 digitalWrite(ADS_RESET, LOW); delay(10);
 digitalWrite(ADS_RESET, HIGH); delay(100);

 Serial.print("ID register: 0x");
 Serial.println(readRegister(REG_ID), HEX);

 writeRegister(REG_INTERFACE, 0x00);

                                             
                                                                              
 writeRegister(REG_INPMUX, 0x01); // AIN0 / AIN1
 sendCommand(CMD_STOP1);
 writeRegister(REG_MODE0, MODE0_VALUE);
 writeRegister(REG_MODE2, MODE2_VALUE);

 sendCommand(CMD_SFOCAL1);                       // self offset calibration
 delay(3000);

 sendCommand(CMD_START1);
 delay(1500);

 initSD();

 if (sdOK)
 {
   if (nPts == 0 && manualSlope <= 0) calRestoreFromSD();
   else calBackupSave();
 }

#if STREAM_WIFI
 connectWiFi(10000);
#endif

#if NET_AUTOSTART
 netEnabled = true;
#endif

#if STREAM_WIFI
 if (netEnabled) { tcpEnsure(); delay(500); }
#endif

 Serial.println("Make sure the stand/cell is EMPTY now...");
 bootZero();

 printInfo();
 printReport();

 timeZeroUs = micros();
 sampleNo = 0;
 nextOutUs = micros() + OUTPUT_PERIOD_US;
 accSum    = 0;
 accCount = 0;
 rateStartMs = millis();

#if SD_AUTOSTART
 if (sdOK) startLogging();
#endif

 Serial.println("Commands: c | e (direction check) | t | z | g | v | a<kg> | k<kg> | s<factor> | l | d<n> | x | i | p | r (SD rec) | w (print log) | f (files) |
n (live stream) | m (serial output mode)\n");

#if STREAM_SERIAL
  if (serialMode != 0)
  {
    Serial.println(CSV_HEADER);
    lastHeaderMs = millis();
  }
#endif
}

// ---------------- Loop ----------------
void loop()
{
  handleSerial();
  wifiMaintain();

 if (waitForDRDY(1000))
 {
   accSum += (double)readADC1();
   accCount++;

   unsigned long nowUs = micros();

                                            
                                                                          
     if ((long)(nowUs - nextOutUs) >= 0 && accCount > 0)
     {
       nextOutUs += OUTPUT_PERIOD_US;
       if ((long)(nowUs - nextOutUs) > (long)OUTPUT_PERIOD_US) nextOutUs = nowUs + OUTPUT_PERIOD_US;

      long raw = (long)llround(accSum / accCount);
      accSum = 0;
      accCount = 0;
      sampleNo++;

      rateCount++;
      if (millis() - rateStartMs >= 1000)
      {
        measuredSps = rateCount;
        rateCount = 0;
        rateStartMs = millis();
      }

      long filtered = filterUpdate(raw);
      long net    = compSign * (filtered - tareOffset); // + = compression, - = tension

      double kgRaw = countsToKg(net);
      zeroTrack(filtered, kgRaw);

      double kg = round(kgRaw / DISPLAY_RES_KG) * DISPLAY_RES_KG;
      if (fabs(kg) < ZERO_DEADBAND_KG) kg = 0;
      if (kg == 0) kg = 0;      // avoid "-0.00"
      double newton = kg * GRAVITY;

      if ((!STREAM_SERIAL || serialMode == 0 || serialMode == 2) &&
         (sampleNo % SERIAL_PRINT_EVERY == 0))
      {
        Serial.print("No = ");       Serial.print(sampleNo);
        Serial.print(" T(s) = ");   Serial.print((nowUs - timeZeroUs) / 1000000.0, 3);
        Serial.print(" RAW = ");       Serial.print(raw);
        Serial.print(" NET = ");      Serial.print(net);
        Serial.print(" WEIGHT(kg) = "); Serial.print(kg, 2);
        Serial.print(" FORCE(N) = "); Serial.print(newton, 2);
        Serial.println(kg > 0 ? " [COMPRESSION +]" : kg < 0 ? " [TENSION -]" : " [ZERO]");
      }

      logSample(sampleNo, nowUs, raw, net, kg, newton);

      if (sampleNo % STREAM_EVERY == 0)
        streamSample(newton, kg);
      }
    }
    else
    {
      Serial.println("ERROR: DRDY timeout.");
      delay(1000);
    }
}


                                       