#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace nl1 {

// Exact bit-banged Microchip/ST 24C16 2 KB (2048 x 8) I2C EEPROM
// Connected to MC68331 GPT Port GP (0xFFF906 DDRGP, 0xFFF907 PORTGP):
//   Bit 4 (0x10) = SDA (open-drain bidirectional)
//   Bit 5 (0x20) = SCL (clock)
// Protocol verified from Nord Lead 1 v2.70 firmware @ 0x10B59C..0x10B890:
//   Device address = 0xA0 | ((addr >> 7) & 0x0E) | R/W
//   Word address   = addr & 0xFF
class I2cEeprom24C16 {
public:
    static constexpr size_t kSize = 2048;

    I2cEeprom24C16() { resetData(); }

    void resetData() {
        data_.fill(0xFF);
        resetBus();
    }

    void resetBus() {
        prevSda_ = true;
        prevScl_ = true;
        sdaDriveLow_ = false;
        state_ = State::Idle;
        bitIdx_ = 0;
        shiftByte_ = 0;
        controlByte_ = 0xA0;
        wordAddr_ = 0;
        readMode_ = false;
    }

    // Update I2C lines from MC68331 GPT Port GP writes.
    // sdaOut: level driven by MCU when sdaIsOutput==true (otherwise pulled high)
    // sclOut: level driven by MCU on SCL
    void updateLines(bool sdaIsOutput, bool sdaOut, bool sclOut) {
        // Effective bus line state (open-drain with pull-ups)
        bool sdaMaster = sdaIsOutput ? sdaOut : true;
        bool scl = sclOut;

        // Detect START (SDA falling while SCL high) and STOP (SDA rising while SCL high)
        if (prevScl_ && scl) {
            if (prevSda_ && !sdaMaster) {
                // START or Repeated START
                state_ = State::RecvControl;
                bitIdx_ = 0;
                shiftByte_ = 0;
                sdaDriveLow_ = false;
                prevSda_ = false;
                prevScl_ = true;
                return;
            } else if (!prevSda_ && sdaMaster && !sdaDriveLow_) {
                // STOP condition
                state_ = State::Idle;
                sdaDriveLow_ = false;
                prevSda_ = true;
                prevScl_ = true;
                return;
            }
        }

        // Rising edge of SCL: sample incoming bit from master
        if (!prevScl_ && scl) {
            switch (state_) {
                case State::RecvControl:
                case State::RecvWordAddr:
                case State::RecvData:
                    shiftByte_ = uint8_t((shiftByte_ << 1) | (sdaMaster ? 1 : 0));
                    bitIdx_++;
                    break;
                case State::SendAck:
                    // Master clocks our ACK bit while we hold SDA low
                    break;
                case State::SendData:
                    // Master samples our driven SDA bit
                    break;
                case State::RecvMasterAck:
                    // Master sends ACK (0) to continue sequential read, or NACK (1)
                    masterAcked_ = !sdaMaster;
                    break;
                default:
                    break;
            }
        }

        // Falling edge of SCL: advance state / setup next SDA output bit
        if (prevScl_ && !scl) {
            switch (state_) {
                case State::RecvControl:
                    if (bitIdx_ == 8) {
                        controlByte_ = shiftByte_;
                        if ((controlByte_ & 0xF0) == 0xA0) {
                            readMode_ = (controlByte_ & 0x01) != 0;
                            wordAddr_ = uint16_t(((controlByte_ & 0x0E) << 7) | (wordAddr_ & 0x00FF));
                            sdaDriveLow_ = true; // ACK!
                            nextAfterAck_ = readMode_ ? State::SendData : State::RecvWordAddr;
                            state_ = State::SendAck;
                        } else {
                            sdaDriveLow_ = false; // NACK unknown address
                            state_ = State::Idle;
                        }
                        bitIdx_ = 0;
                    }
                    break;

                case State::RecvWordAddr:
                    if (bitIdx_ == 8) {
                        wordAddr_ = uint16_t((wordAddr_ & 0x0700) | shiftByte_);
                        sdaDriveLow_ = true; // ACK!
                        nextAfterAck_ = State::RecvData;
                        state_ = State::SendAck;
                        bitIdx_ = 0;
                    }
                    break;

                case State::RecvData:
                    if (bitIdx_ == 8) {
                        data_[wordAddr_ & 0x07FF] = shiftByte_;
                        // 24C16 page write wraps within 16-byte page, or sequential byte write
                        wordAddr_ = uint16_t((wordAddr_ & 0x07F0) | ((wordAddr_ + 1) & 0x000F));
                        dirty_ = true;
                        sdaDriveLow_ = true; // ACK!
                        nextAfterAck_ = State::RecvData;
                        state_ = State::SendAck;
                        bitIdx_ = 0;
                    }
                    break;

                case State::SendAck:
                    state_ = nextAfterAck_;
                    bitIdx_ = 0;
                    if (state_ == State::SendData) {
                        shiftByte_ = data_[wordAddr_ & 0x07FF];
                        wordAddr_ = uint16_t((wordAddr_ + 1) & 0x07FF);
                        sdaDriveLow_ = ((shiftByte_ & 0x80) == 0);
                    } else {
                        sdaDriveLow_ = false;
                    }
                    break;

                case State::SendData:
                    bitIdx_++;
                    if (bitIdx_ == 8) {
                        sdaDriveLow_ = false; // Release SDA for master ACK/NACK
                        state_ = State::RecvMasterAck;
                        bitIdx_ = 0;
                    } else {
                        shiftByte_ <<= 1;
                        sdaDriveLow_ = ((shiftByte_ & 0x80) == 0);
                    }
                    break;

                case State::RecvMasterAck:
                    if (masterAcked_) {
                        state_ = State::SendData;
                        bitIdx_ = 0;
                        shiftByte_ = data_[wordAddr_ & 0x07FF];
                        wordAddr_ = uint16_t((wordAddr_ + 1) & 0x07FF);
                        sdaDriveLow_ = ((shiftByte_ & 0x80) == 0);
                    } else {
                        sdaDriveLow_ = false;
                        state_ = State::Idle;
                    }
                    break;

                default:
                    sdaDriveLow_ = false;
                    break;
            }
        }

        prevSda_ = sdaMaster;
        prevScl_ = scl;
    }

    // Returns current SDA pin state as seen by MCU input
    bool readSda(bool sdaIsOutput, bool sdaOut) const {
        bool sdaMaster = sdaIsOutput ? sdaOut : true;
        return sdaMaster && !sdaDriveLow_;
    }

    const std::array<uint8_t, kSize>& data() const { return data_; }
    std::array<uint8_t, kSize>& data() { return data_; }

    void loadData(const uint8_t* src, size_t len) {
        size_t n = len < kSize ? len : kSize;
        if (src && n > 0) std::memcpy(data_.data(), src, n);
    }

    bool consumeDirty() {
        bool d = dirty_;
        dirty_ = false;
        return d;
    }

private:
    enum class State {
        Idle,
        RecvControl,
        RecvWordAddr,
        RecvData,
        SendAck,
        SendData,
        RecvMasterAck
    };

    std::array<uint8_t, kSize> data_{};
    State state_ = State::Idle;
    State nextAfterAck_ = State::Idle;
    bool prevSda_ = true;
    bool prevScl_ = true;
    bool sdaDriveLow_ = false;
    bool masterAcked_ = false;
    bool readMode_ = false;
    bool dirty_ = false;
    int bitIdx_ = 0;
    uint8_t shiftByte_ = 0;
    uint8_t controlByte_ = 0xA0;
    uint16_t wordAddr_ = 0;
};

} // namespace nl1
