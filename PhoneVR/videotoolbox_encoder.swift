import CoreMedia
import CoreVideo
import Darwin
import Foundation
import VideoToolbox

// Encodes PhoneVR frames with the Mac's hardware H.264 encoder. The plugin, running in
// CrossOver, connects over loopback; nothing is reachable from the network.
//
// All integers are little-endian UInt32 unless noted.
//   hello     "PVRE", version 1, width, height, kbps, fps          -> status (0 = ready)
//   frame     1, key, timestampMs (Int64), size, I420 bytes        -> status, size, Annex B bytes
//   bitrate   2, kbps                                              -> status, 0
// Frame status: 0 encoded, 1 skipped by the encoder, 2 failed.
let port = UInt16(CommandLine.arguments.dropFirst().first ?? "8767") ?? 8767

struct Failure: Error { let stage: String; let status: OSStatus }
func check(_ stage: String, _ status: OSStatus) throws { if status != noErr { throw Failure(stage: stage, status: status) } }

final class Encoder {
    let width: Int, height: Int
    private var session: VTCompressionSession
    private var output: [UInt8] = []
    private var outcome: UInt32 = 1

    init(width: Int, height: Int, kbps: Int, fps: Int) throws {
        self.width = width; self.height = height
        var created: VTCompressionSession?
        let source = [kCVPixelBufferPixelFormatTypeKey: kCVPixelFormatType_420YpCbCr8Planar, kCVPixelBufferIOSurfacePropertiesKey: [:] as CFDictionary] as [CFString: Any] as CFDictionary
        // Low-latency rate control returns each frame immediately; older systems may lack it.
        for lowLatency in [true, false] where created == nil {
            var spec: [CFString: Any] = [kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder: true]
            if lowLatency { spec[kVTVideoEncoderSpecification_EnableLowLatencyRateControl] = true }
            VTCompressionSessionCreate(allocator: nil, width: Int32(width), height: Int32(height), codecType: kCMVideoCodecType_H264,
                encoderSpecification: spec as CFDictionary, imageBufferAttributes: source, compressedDataAllocator: nil,
                outputCallback: nil, refcon: nil, compressionSessionOut: &created)
        }
        guard let session = created else { throw Failure(stage: "hardware encoder", status: -1) }
        self.session = session
        func set(_ key: CFString, _ value: CFTypeRef) throws { try check("\(key)", VTSessionSetProperty(session, key: key, value: value)) }
        try set(kVTCompressionPropertyKey_RealTime, kCFBooleanTrue)
        try set(kVTCompressionPropertyKey_AllowFrameReordering, kCFBooleanFalse)
        try set(kVTCompressionPropertyKey_ProfileLevel, kVTProfileLevel_H264_ConstrainedBaseline_AutoLevel)
        try set(kVTCompressionPropertyKey_AverageBitRate, kbps * 1000 as CFNumber)
        try set(kVTCompressionPropertyKey_ExpectedFrameRate, fps as CFNumber)
        // The plugin requests key frames itself.
        try set(kVTCompressionPropertyKey_MaxKeyFrameInterval, 100_000 as CFNumber)
        try set(kVTCompressionPropertyKey_YCbCrMatrix, kCVImageBufferYCbCrMatrix_ITU_R_601_4)
        try check("prepare", VTCompressionSessionPrepareToEncodeFrames(session))
    }
    deinit { VTCompressionSessionInvalidate(session) }

    func setBitrate(_ kbps: Int) -> Bool {
        VTSessionSetProperty(session, key: kVTCompressionPropertyKey_AverageBitRate, value: kbps * 1000 as CFNumber) == noErr
    }

    func encode(_ frame: [UInt8], key: Bool, timestamp: Int64) -> (UInt32, [UInt8]) {
        guard let pool = VTCompressionSessionGetPixelBufferPool(session) else { return (2, []) }
        var made: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &made) == kCVReturnSuccess, let image = made,
              CVPixelBufferLockBaseAddress(image, []) == kCVReturnSuccess else { return (2, []) }
        frame.withUnsafeBytes { bytes in
            var offset = 0
            for plane in 0..<3 {
                let w = plane == 0 ? width : width / 2, h = plane == 0 ? height : height / 2
                let stride = CVPixelBufferGetBytesPerRowOfPlane(image, plane)
                if let base = CVPixelBufferGetBaseAddressOfPlane(image, plane) {
                    for y in 0..<h { memcpy(base + y * stride, bytes.baseAddress! + offset + y * w, w) }
                }
                offset += w * h
            }
        }
        CVPixelBufferUnlockBaseAddress(image, [])
        output.removeAll(keepingCapacity: true); outcome = 1
        let properties = key ? [kVTEncodeFrameOptionKey_ForceKeyFrame: true] as CFDictionary : nil
        let status = VTCompressionSessionEncodeFrame(session, imageBuffer: image, presentationTimeStamp: CMTime(value: timestamp, timescale: 1000),
            duration: .invalid, frameProperties: properties, infoFlagsOut: nil) { [self] status, flags, sample in
            if status != noErr { outcome = 2 } else if !flags.contains(.frameDropped), let sample = sample { outcome = append(sample) ? 0 : 2 }
        }
        // Waits for the callback, so exactly one answer belongs to this frame.
        guard status == noErr, VTCompressionSessionCompleteFrames(session, untilPresentationTimeStamp: .invalid) == noErr else { return (2, []) }
        return (outcome, outcome == 0 ? output : [])
    }

    // Length-prefixed units become start codes; parameter sets precede every key frame.
    private func append(_ sample: CMSampleBuffer) -> Bool {
        guard let data = CMSampleBufferGetDataBuffer(sample), let format = CMSampleBufferGetFormatDescription(sample) else { return false }
        let start: [UInt8] = [0, 0, 0, 1]
        let info = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false) as? [[CFString: Any]]
        if !(info?.first?[kCMSampleAttachmentKey_NotSync] as? Bool ?? false) {
            var count = 0
            guard CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format, parameterSetIndex: 0, parameterSetPointerOut: nil, parameterSetSizeOut: nil, parameterSetCountOut: &count, nalUnitHeaderLengthOut: nil) == noErr else { return false }
            for i in 0..<count {
                var bytes: UnsafePointer<UInt8>?, size = 0
                guard CMVideoFormatDescriptionGetH264ParameterSetAtIndex(format, parameterSetIndex: i, parameterSetPointerOut: &bytes, parameterSetSizeOut: &size, parameterSetCountOut: nil, nalUnitHeaderLengthOut: nil) == noErr, let bytes = bytes else { return false }
                output += start; output += UnsafeBufferPointer(start: bytes, count: size)
            }
        }
        let total = CMBlockBufferGetDataLength(data)
        var units = [UInt8](repeating: 0, count: total)
        guard CMBlockBufferCopyDataBytes(data, atOffset: 0, dataLength: total, destination: &units) == noErr else { return false }
        var at = 0
        while at + 4 <= total {
            let size = units[at..<at + 4].reduce(0) { $0 << 8 | Int($1) }
            guard size > 0, at + 4 + size <= total else { return false }
            output += start; output += units[at + 4..<at + 4 + size]; at += 4 + size
        }
        return at == total
    }
}

final class Client {
    let fd: Int32
    init(_ fd: Int32) { self.fd = fd }
    func read(_ count: Int) -> [UInt8]? {
        var out = [UInt8](repeating: 0, count: count), done = 0
        while done < count {
            let n = out.withUnsafeMutableBytes { recv(fd, $0.baseAddress! + done, count - done, 0) }
            if n <= 0 { return nil }
            done += n
        }
        return out
    }
    func numbers(_ count: Int) -> [UInt32]? {
        read(count * 4)?.withUnsafeBytes { raw in (0..<count).map { UInt32(littleEndian: raw.loadUnaligned(fromByteOffset: $0 * 4, as: UInt32.self)) } }
    }
    func write(_ values: [UInt32], _ payload: [UInt8] = []) -> Bool {
        let bytes = values.flatMap { v in withUnsafeBytes(of: v.littleEndian) { Array($0) } } + payload
        var done = 0
        while done < bytes.count {
            let n = bytes.withUnsafeBytes { send(fd, $0.baseAddress! + done, bytes.count - done, 0) }
            if n <= 0 { return false }
            done += n
        }
        return true
    }
    func serve() {
        guard let hello = numbers(6), hello[0] == 0x4552_5650, hello[1] == 1 else { return }
        let (w, h, kbps, fps) = (Int(hello[2]), Int(hello[3]), Int(hello[4]), Int(hello[5]))
        guard (64...4096).contains(w), (64...2048).contains(h), w % 2 == 0, h % 2 == 0, (500...20000).contains(kbps), (10...60).contains(fps) else { _ = write([2]); return }
        let encoder: Encoder
        do { encoder = try Encoder(width: w, height: h, kbps: kbps, fps: fps) } catch { print("Encoder unavailable: \(error)"); _ = write([1]); return }
        guard write([0]) else { return }
        print("Encoding \(w)x\(h) at \(kbps) kbps")
        var frames = 0
        defer { print("Stream ended after \(frames) frames") }
        while let type = numbers(1)?.first {
            if type == 1 {
                guard let head = numbers(4), Int(head[3]) == w * h * 3 / 2, let frame = read(Int(head[3])) else { return }
                let timestamp = Int64(bitPattern: UInt64(head[1]) | UInt64(head[2]) << 32)
                let (status, data) = autoreleasepool { encoder.encode(frame, key: head[0] != 0, timestamp: timestamp) }
                frames += 1
                guard write([status, UInt32(data.count)], data) else { return }
            } else if type == 2 {
                guard let rate = numbers(1)?.first, write([(500...20000).contains(rate) && encoder.setBitrate(Int(rate)) ? 0 : 2, 0]) else { return }
            } else { return }
        }
    }
}

setvbuf(stdout, nil, _IOLBF, 0)
signal(SIGPIPE, SIG_IGN)
let listener = socket(AF_INET, SOCK_STREAM, 0)
var on: Int32 = 1
setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, socklen_t(MemoryLayout<Int32>.size))
var address = sockaddr_in()
address.sin_family = sa_family_t(AF_INET); address.sin_port = port.bigEndian; address.sin_addr.s_addr = UInt32(INADDR_LOOPBACK).bigEndian
let bound = withUnsafePointer(to: &address) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(listener, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) } }
guard bound == 0, listen(listener, 2) == 0 else { fputs("Cannot listen on port \(port)\n", stderr); exit(1) }
var actual = sockaddr_in(), length = socklen_t(MemoryLayout<sockaddr_in>.size)
_ = withUnsafeMutablePointer(to: &actual) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { getsockname(listener, $0, &length) } }
print("VideoToolbox encoder ready on 127.0.0.1:\(UInt16(bigEndian: actual.sin_port))")
while true {
    let fd = accept(listener, nil, nil)
    if fd < 0 { continue }
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, socklen_t(MemoryLayout<Int32>.size))
    // One stream at a time; a client that stops sending for ten seconds is dropped.
    var idle = timeval(tv_sec: 10, tv_usec: 0)
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &idle, socklen_t(MemoryLayout<timeval>.size))
    Client(fd).serve()
    close(fd)
}
