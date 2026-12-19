import { type LineConfig, type UsbSerialDriver } from "./driver";
/** The 7 byte payload of SET_LINE_CODING (CDC 1.1, 6.2.12). */
export declare const cdcLineCoding: (config: LineConfig) => Uint8Array<ArrayBuffer>;
export declare const createCdcAcmDriver: (device: USBDevice) => UsbSerialDriver;
