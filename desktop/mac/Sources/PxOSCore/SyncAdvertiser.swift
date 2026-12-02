import Foundation
import dnssd

/// PxOS Sync's advertisement on the local network: a DNS-SD service of type
/// `_pxos-sync._tcp` on the port it listens on, published with Bonjour (the Mac's own
/// mDNS responder), so the device finds this Mac by itself and nobody types an address.
/// The service's name is the Mac's computer name, as Bonjour gives it; the device shows it.
///
/// A Linux front end would publish the same service through Avahi (avahi-daemon, over
/// D-Bus or `avahi-publish -s`), and a Windows one through `DnsServiceRegister` (dnsapi,
/// Windows 10 1809 and later) or Bonjour for Windows. docs/sync-app.md says more.
public final class SyncAdvertiser {
    public static let serviceType = "_pxos-sync._tcp"

    private var ref: DNSServiceRef?

    /// Publishes the service on `port`. `localOnly` keeps it on this Mac (the tests, and a
    /// listener that takes connections from this Mac only); else every interface hears it.
    /// `name` nil uses the computer name.
    public init(port: UInt16, name: String? = nil, localOnly: Bool = false) throws {
        var r: DNSServiceRef?
        let interface = localOnly ? kDNSServiceInterfaceIndexLocalOnly : 0
        let err = DNSServiceRegister(&r, 0, interface, name, Self.serviceType, nil, nil, port.bigEndian, 0, nil, nil,
                                     nil)
        guard err == kDNSServiceErr_NoError, let r else {
            throw AdvertiseError(code: err)
        }
        ref = r
    }

    /// Withdraws the service. Also done when the advertiser goes.
    public func stop() {
        if let ref { DNSServiceRefDeallocate(ref) }
        ref = nil
    }

    public var isAdvertising: Bool { ref != nil }

    deinit { stop() }

    /// The Mac's name as Bonjour publishes it, and as the device shows it.
    public static func computerName() -> String {
        Host.current().localizedName ?? "This Mac"
    }
}

public struct AdvertiseError: Error, CustomStringConvertible {
    public let code: DNSServiceErrorType
    public var description: String { "could not advertise on the network (DNS-SD error \(code))" }
}
