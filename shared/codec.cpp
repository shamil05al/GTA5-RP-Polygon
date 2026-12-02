#include "codec.h"

namespace gmp {

namespace {
constexpr size_t kMaxEntitiesPerSnapshot = 2048;
constexpr uint32_t kSnapshotMagic = 0x534E4150;  // 'PANS'
}  // namespace

size_t EncodeSnapshot(const Snapshot& snapshot, std::vector<uint8_t>& out) {
    const size_t start = out.size();

    ByteWriter writer(out);
    writer.U32(kSnapshotMagic);
    writer.U32(snapshot.serverTick);

    const uint16_t count = static_cast<uint16_t>(
        snapshot.entities.size() > kMaxEntitiesPerSnapshot ? kMaxEntitiesPerSnapshot
                                                           : snapshot.entities.size());
    writer.U16(count);

    for (uint16_t i = 0; i < count; ++i) {
        const EntitySnapshot& entity = snapshot.entities[i];

        writer.U64(entity.netId.id);
        writer.U32(entity.netId.generation);
        writer.QPosValue(entity.position);
        writer.QAngleValue(entity.rotation);
        writer.QVelValue(entity.velocity);
        writer.U16(entity.stateFlags);
        writer.U8(entity.healthPct);
        writer.U8(entity.deltaMask);
        writer.U32(entity.modelHash);
        writer.U8(entity.type);
    }

    return out.size() - start;
}

bool DecodeSnapshot(const uint8_t* data, size_t size, Snapshot& out) {
    out.entities.clear();

    if (data == nullptr || size < 10) return false;

    ByteReader reader(data, size);

    if (reader.U32() != kSnapshotMagic) return false;

    out.serverTick = reader.U32();

    const uint16_t count = reader.U16();
    if (count > kMaxEntitiesPerSnapshot) return false;

    out.entities.reserve(count);

    for (uint16_t i = 0; i < count; ++i) {
        EntitySnapshot entity;

        entity.netId.id = reader.U64();
        entity.netId.generation = reader.U32();
        entity.position = reader.ReadQPos();
        entity.rotation = reader.ReadQAngle();
        entity.velocity = reader.ReadQVel();
        entity.stateFlags = reader.U16();
        entity.healthPct = reader.U8();
        entity.deltaMask = reader.U8();
        entity.modelHash = reader.U32();
        entity.type = reader.U8();

        if (reader.Failed()) {
            out.entities.clear();
            return false;
        }

        out.entities.push_back(entity);
    }

    return !reader.Failed();
}

}  // namespace gmp
