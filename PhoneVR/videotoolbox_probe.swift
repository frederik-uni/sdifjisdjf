import Foundation
import CoreVideo
import CoreMedia
import VideoToolbox
import Darwin

// Standalone hardware-only smoke test. Never touches the game or network.
final class Result {
    var status: OSStatus = -1
    var bytes = 0
}
let result = Result()
let callback: VTCompressionOutputCallback = { ref, _, status, _, sample in
    guard let ref = ref else { return }
    let r = Unmanaged<Result>.fromOpaque(ref).takeUnretainedValue()
    r.status = status
    if let sample = sample, let data = CMSampleBufferGetDataBuffer(sample) {
        r.bytes = CMBlockBufferGetDataLength(data)
    }
}
func fail(_ stage: String, _ status: OSStatus) -> Never {
    fputs("\(stage): \(status)\n", stderr)
    exit(1)
}
let spec = [kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder: true] as CFDictionary
var session: VTCompressionSession?
let status = VTCompressionSessionCreate(allocator: nil, width: 640, height: 480,
    codecType: kCMVideoCodecType_H264, encoderSpecification: spec,
    imageBufferAttributes: nil, compressedDataAllocator: nil,
    outputCallback: callback, refcon: Unmanaged.passUnretained(result).toOpaque(),
    compressionSessionOut: &session)
guard status == noErr, let encoder = session else { fail("hardware session", status) }
func check(_ stage: String, _ status: OSStatus) { if status != noErr { fail(stage, status) } }
check("real time", VTSessionSetProperty(encoder, key: kVTCompressionPropertyKey_RealTime, value: kCFBooleanTrue))
check("no reordering", VTSessionSetProperty(encoder, key: kVTCompressionPropertyKey_AllowFrameReordering, value: kCFBooleanFalse))
check("prepare", VTCompressionSessionPrepareToEncodeFrames(encoder))
var buffer: CVPixelBuffer?
let created = CVPixelBufferCreate(nil, 640, 480, kCVPixelFormatType_32BGRA, nil, &buffer)
guard created == kCVReturnSuccess, let pixels = buffer else { fail("pixel buffer", created) }
check("lock", CVPixelBufferLockBaseAddress(pixels, []))
if let base = CVPixelBufferGetBaseAddress(pixels) { memset(base, 0, CVPixelBufferGetDataSize(pixels)) }
check("unlock", CVPixelBufferUnlockBaseAddress(pixels, []))
check("encode", VTCompressionSessionEncodeFrame(encoder, imageBuffer: pixels,
    presentationTimeStamp: .zero, duration: CMTime(value: 1, timescale: 30),
    frameProperties: nil, sourceFrameRefcon: nil, infoFlagsOut: nil))
check("flush", VTCompressionSessionCompleteFrames(encoder, untilPresentationTimeStamp: .invalid))
VTCompressionSessionInvalidate(encoder)
guard result.status == noErr, result.bytes > 0 else { fail("output", result.status) }
print("Hardware H.264 sample: \(result.bytes) bytes")
