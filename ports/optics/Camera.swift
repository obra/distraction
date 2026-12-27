// Video only. Emit host-clock nanoseconds and the requested luma rectangle.
import AVFoundation
import Foundation

let args = CommandLine.arguments
guard args.count == 6 || (args.count == 7 && args[6] == "--lock"), let x = Int(args[2]), let y = Int(args[3]),
      let width = Int(args[4]), let height = Int(args[5]),
      x >= 0, y >= 0, width > 0, height > 0,
      x + width <= 1920, y + height <= 1080 else { exit(2) }

let region = (x, y, width, height)
let session = AVCaptureSession()
final class Frames: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate {
    // Let exposure settle on the chart, then hold it across lamp changes.
    var count = 0
    func captureOutput(_ output: AVCaptureOutput, didOutput sample: CMSampleBuffer,
                       from connection: AVCaptureConnection) {
        count += 1
        if count == 36 && args.count == 7 {
            let device = devices[0]
            guard device.isExposureModeSupported(.locked) else { exit(5) }
            do {
                try device.lockForConfiguration()
                device.exposureMode = .locked
                if device.isWhiteBalanceModeSupported(.locked) { device.whiteBalanceMode = .locked }
                if device.isFocusModeSupported(.locked) { device.focusMode = .locked }
                device.unlockForConfiguration()
            } catch { exit(6) }
        }
        let (x, y, width, height) = region
        guard let buffer = sample.imageBuffer, let clock = session.synchronizationClock,
              CVPixelBufferGetWidth(buffer) == 1920, CVPixelBufferGetHeight(buffer) == 1080,
              CVPixelBufferGetPlaneCount(buffer) == 2 else { exit(4) }
        let time = CMSyncConvertTime(sample.presentationTimeStamp, from: clock, to: CMClockGetHostTimeClock())
        var ns = time.convertScale(1_000_000_000, method: .default).value.littleEndian
        CVPixelBufferLockBaseAddress(buffer, .readOnly)
        defer { CVPixelBufferUnlockBaseAddress(buffer, .readOnly) }
        let base = CVPixelBufferGetBaseAddressOfPlane(buffer, 0)!
        let stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, 0)
        var data = Data(bytes: &ns, count: 8)
        data.reserveCapacity(8 + height * width)
        for row in y..<(y + height) {
            data.append(base.advanced(by: row * stride + x).assumingMemoryBound(to: UInt8.self), count: width)
        }
        FileHandle.standardOutput.write(data)
    }
}

let devices = AVCaptureDevice.DiscoverySession(deviceTypes: [.builtInWideAngleCamera],
    mediaType: .video, position: .unspecified).devices.filter { $0.localizedName == args[1] }
guard devices.count == 1 else { exit(3) }
let input = try AVCaptureDeviceInput(device: devices[0])
let frames = Frames()
let output = AVCaptureVideoDataOutput()
session.sessionPreset = .hd1920x1080
session.addInput(input)
output.videoSettings = [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_420YpCbCr8BiPlanarFullRange]
output.alwaysDiscardsLateVideoFrames = true
output.setSampleBufferDelegate(frames, queue: DispatchQueue(label: "panel"))
session.addOutput(output)
session.startRunning()
RunLoop.main.run()
