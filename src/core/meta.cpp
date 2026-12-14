#include "meta.h"

#include "abytes.h"
#include "afile.h"
#include "averify.h"

#include <array>

namespace core::meta {

    namespace {

        constexpr std::size_t kMagicSize = 16;
        constexpr std::size_t kSha256Size = 32;
        constexpr std::size_t kHeaderSize = kMagicSize + 4 + 4 + kSha256Size;
        constexpr std::uint32_t kVersion = 1;
        constexpr alx::uint_64 kMaxFileSize = 256u * 1024u * 1024u;
        constexpr std::uint8_t kMagicXor = 0x5A;

        // Obfuscated "AXC_META_JSBN_V1" so this binary never contains the raw magic sequence.
        constexpr std::array<std::uint8_t, kMagicSize> kEncodedMagic = {
            'A' ^ kMagicXor,
            'X' ^ kMagicXor,
            'C' ^ kMagicXor,
            '_' ^ kMagicXor,
            'M' ^ kMagicXor,
            'E' ^ kMagicXor,
            'T' ^ kMagicXor,
            'A' ^ kMagicXor,
            '_' ^ kMagicXor,
            'J' ^ kMagicXor,
            'S' ^ kMagicXor,
            'B' ^ kMagicXor,
            'N' ^ kMagicXor,
            '_' ^ kMagicXor,
            'V' ^ kMagicXor,
            '1' ^ kMagicXor,
        };

        std::array<std::uint8_t, kMagicSize> decode_magic() {
            std::array<std::uint8_t, kMagicSize> m{};
            for (std::size_t i = 0; i < kMagicSize; ++i)
                m[i] = static_cast<std::uint8_t>(kEncodedMagic[i] ^ kMagicXor);
            return m;
        }

        std::uint16_t read_u16_le(const alx::uint_8* _p) {
            return static_cast<std::uint16_t>(_p[0]) | (static_cast<std::uint16_t>(_p[1]) << 8);
        }

        std::uint32_t read_u32_le(const alx::uint_8* _p) {
            return static_cast<std::uint32_t>(_p[0]) | (static_cast<std::uint32_t>(_p[1]) << 8) |
                   (static_cast<std::uint32_t>(_p[2]) << 16) | (static_cast<std::uint32_t>(_p[3]) << 24);
        }

        bool parse_payload(const alx::bytes_view& _payload, const std::string* _key, std::string* _out) {
            if (_payload.size() < 4) return false;
            const std::uint32_t count = read_u32_le(_payload.data());
            alx::uint_64 pos = 4;
            bool found = (_key == nullptr);
            for (std::uint32_t i = 0; i < count; ++i) {
                if (pos + 2 > _payload.size()) return false;
                const std::uint16_t name_len = read_u16_le(_payload.data() + pos);
                pos += 2;
                if (pos + name_len + 4 > _payload.size()) return false;
                const alx::uint_64 name_pos = pos;
                pos += name_len;
                const std::uint32_t data_len = read_u32_le(_payload.data() + pos);
                pos += 4;
                if (pos + data_len + 1 > _payload.size()) return false;
                if (_key && !found && name_len == _key->size() &&
                    _payload.equa(_key->data(), name_len, name_pos)) {
                    if (_out) *_out = _payload.mid_view(pos, data_len).to_string();
                    found = true;
                }
                pos += data_len + 1;
            }
            return found && pos == _payload.size();
        }

        bool scan_view(const alx::bytes_view& _view, const std::string* _key, std::string* _out) {
            if (_view.size() < kHeaderSize) return false;
            const auto magic = decode_magic();
            alx::uint_64 from = 0;
            while (from + kHeaderSize <= _view.size()) {
                const alx::uint_64 hit = _view.find(magic.data(), kMagicSize, from);
                if (hit == alx::uint_64_npos) return false;
                const alx::uint_64 remaining = _view.size() - hit;
                if (remaining >= kHeaderSize) {
                    const std::uint32_t ver = read_u32_le(_view.data() + hit + kMagicSize);
                    const std::uint32_t payload_len = read_u32_le(_view.data() + hit + kMagicSize + 4);
                    if (ver == kVersion && payload_len > 0 && payload_len <= remaining - kHeaderSize) {
                        const alx::bytes_view payload = _view.mid_view(hit + kHeaderSize, payload_len);
                        const alx::bytes digest =
                            alx::bytes::from_hex(alx::verify::exec(alx::verify::SHA_256, payload));
                        if (digest.size() == kSha256Size && _view.equa(digest, hit + kMagicSize + 8) &&
                            parse_payload(payload, _key, _out)) {
                            return true;
                        }
                    }
                }
                from = hit + 1;
            }
            return false;
        }

        bool read_file_bytes(const std::string& _file_path, alx::bytes& _buf) {
            const alx::file_info fi(_file_path);
            if (!fi.is_exist() || fi.is_dir() || fi.size() < kHeaderSize || fi.size() > kMaxFileSize)
                return false;
            bool ok = false;
            _buf = alx::file::read_all(fi, &ok);
            return ok && _buf.size() >= kHeaderSize;
        }

    } // namespace

    bool extract_buffer(const std::uint8_t* _data, std::size_t _size,
                        const std::string& _key, std::string& _out) {
        if (!_data || _size < kHeaderSize) return false;
        const alx::bytes buf(_data, _size);
        return scan_view(alx::bytes_view(buf), &_key, &_out);
    }

    bool extract(const std::string& _file_path, const std::string& _key, std::string& _out) {
        alx::bytes buf;
        if (!read_file_bytes(_file_path, buf)) return false;
        return scan_view(alx::bytes_view(buf), &_key, &_out);
    }

    bool has_meta(const std::string& _file_path) {
        alx::bytes buf;
        if (!read_file_bytes(_file_path, buf)) return false;
        return scan_view(alx::bytes_view(buf), nullptr, nullptr);
    }

} // namespace core::meta
