# rbp 2.21 — RTTI classes, vtables and virtual functions

Recovered by `tools/decomp/rtti.py` from the owner's firmware. Addresses are VAs in `rbp`.

## BrowseUiIf

- typeinfo `0x392f88` (si) : juce::DeletedAtShutdown
## BrowseUiIf

- vtable `0x392f68` offset 0: `0xb3358`
- virtual functions: `0xb3358`(slot 0)

## GuiIf

- typeinfo `0x392fb0` (si) : juce::DeletedAtShutdown
## GuiIf

- vtable `0x392f98` offset 0: `0xb39b0`
- virtual functions: `0xb39b0`(slot 0)

## TotalMainIf

- typeinfo `0x393100` (vmi) : juce::DeletedAtShutdown, uif::UiObject
## TotalMainIf

- vtable `0x3930d0` offset 0: `0xb4a18` `0xb4af4`
- vtable `0x3930e0` offset -4: `0xb4a10` `0xb4aec`
- virtual functions: `0xb4a10`(slot 0) `0xb4a18`(slot 0) `0xb4aec`(slot 1) `0xb4af4`(slot 1)

## allinone_debug::DebugMain

- typeinfo `0x35c6c8` (si) : common::CommonMessageReceiver
## allinone_debug::DebugMain

- vtable `0x35c690` offset 0: `0x2ac84` `0x2acd4` `0x40040` `0x2ae84`
- virtual functions: `0x2ac84`(slot 0) `0x2acd4`(slot 1) `0x2ae84`(slot 3) `0x40040`(slot 2)

## allinone_debug::DebugSub

- typeinfo `0x35c71c` (vmi) : juce::Thread, common::CommonMessageQueue
## allinone_debug::DebugSub

- vtable `0x35c6d8` offset 0: `0x2af98` `0x2b030` `0x2b260`
- vtable `0x35c6ec` offset -60: `0x2af90` `0x2b028`
- virtual functions: `0x2af90`(slot 0) `0x2af98`(slot 0) `0x2b028`(slot 1) `0x2b030`(slot 1) `0x2b260`(slot 2)

## common::AbstractFileReadDec

- typeinfo `0x35d070` (si) : common::AbstractFileReader
## common::AbstractFileReadDec

- vtable `0x35d010` offset 0: `0x311f0` `0x31188` `0xecc4` `0x2f3d0` `0x2f39c` `0x2f344` `0x306b8`
- virtual functions: `0x2f344`(slot 5) `0x2f39c`(slot 4) `0x2f3d0`(slot 3) `0x306b8`(slot 6) `0x31188`(slot 1) `0x311f0`(slot 0)

## common::AbstractFileReader

- typeinfo `0x35ce50` (class)
## common::AbstractFileReader

- vtable `0x35ce28` offset 0: `0x2f2e4` `0x2f5a0` `0xecc4` `0xecc4` `0x2f260`
- virtual functions: `0x2f260`(slot 4) `0x2f2e4`(slot 0) `0x2f5a0`(slot 1)

## common::AbstractReader

- typeinfo `0x35da88` (si) : common::ReaderOwner
## common::AbstractReader


## common::CommonMessage

- typeinfo `0x35c660` (si) : juce::Message
## common::CommonMessage

- vtable `0x35c650` offset 0: `0x2af48`
- virtual functions: `0x2af48`(slot 0)

## common::CommonMessageQueue

- typeinfo `0x35ddb0` (class)
## common::CommonMessageQueue

- vtable `0x35dd80` offset 0: `0x3fd58` `0x3fe18`
- virtual functions: `0x3fd58`(slot 0) `0x3fe18`(slot 1)

## common::CommonMessageReceiver

- typeinfo `0x35ddf4` (si) : juce::MessageListener
## common::CommonMessageReceiver

- vtable `0x35ddb8` offset 0: `0x3fff8`
- virtual functions: `0x3fff8`(slot 0)

## common::Cue

- typeinfo `0x35daa4` (si) : common::ReaderOwner
## common::Cue


## common::FileReadAac

- typeinfo `0x35cf50` (si) : common::AbstractFileReadDec
## common::FileReadAac

- vtable `0x35ce78` offset 0: `0x2d598` `0x2d4d8` `0x2dc28` `0x2f3d0` `0x2f39c` `0x2f344` `0x306b8`
- virtual functions: `0x2d4d8`(slot 1) `0x2d598`(slot 0) `0x2dc28`(slot 2)

## common::FileReadAiff

- typeinfo `0x35cfd0` (si) : common::AbstractFileReader
## common::FileReadAiff

- vtable `0x35cf90` offset 0: `0x2ffc4` `0x30040` `0x2fb30` `0x2f768` `0x2f260`
- virtual functions: `0x2f768`(slot 3) `0x2fb30`(slot 2) `0x2ffc4`(slot 0) `0x30040`(slot 1)

## common::FileReadCallback

- typeinfo `0x35da94` (class)
## common::FileReadCallback


## common::FileReadMp3

- typeinfo `0x35d338` (si) : common::AbstractFileReadDec
## common::FileReadMp3

- vtable `0x35d2a8` offset 0: `0x31500` `0x315a4` `0x33834` `0x2f3d0` `0x2f39c` `0x2f344` `0x306b8`
- virtual functions: `0x31500`(slot 0) `0x315a4`(slot 1) `0x33834`(slot 2)

## common::FileReadMp4

- typeinfo `0x35d470` (si) : common::AbstractFileReadDec
## common::FileReadMp4

- vtable `0x35d3a0` offset 0: `0x34ae8` `0x34bc8` `0x36ccc` `0x2f3d0` `0x2f39c` `0x2f344` `0x306b8`
- virtual functions: `0x34ae8`(slot 0) `0x34bc8`(slot 1) `0x36ccc`(slot 2)

## common::FileReadWav

- typeinfo `0x35d5c0` (si) : common::AbstractFileReader
## common::FileReadWav

- vtable `0x35d580` offset 0: `0x378d0` `0x3794c` `0x375e0` `0x37298` `0x2f260`
- virtual functions: `0x37298`(slot 3) `0x375e0`(slot 2) `0x378d0`(slot 0) `0x3794c`(slot 1)

## common::GpioCallback

- typeinfo `0x422afc` (class)
## common::GpioCallback

- vtable `0x422540` offset 0: `0x23cd0c`
- virtual functions: `0x23cd0c`(slot 0)

## common::GpioManager

- typeinfo `0x35ca30` (vmi) : juce::Timer, juce::Thread
## common::GpioManager

- vtable `0x35c9e8` offset 0: `0x2bcc8` `0x2bd50` `0x2bd6c` `0x2bc18`
- vtable `0x35ca00` offset -20: `0x2bcc0` `0x2bd48` `0x2bc10`
- virtual functions: `0x2bc10`(slot 2) `0x2bc18`(slot 3) `0x2bcc0`(slot 0) `0x2bcc8`(slot 0) `0x2bd48`(slot 1) `0x2bd50`(slot 1) `0x2bd6c`(slot 2)

## common::HidInput

- typeinfo `0x35cb84` (class)
## common::HidInput

- vtable `0x35cb58` offset 0: `0x2c284` `0x2c2d4`
- virtual functions: `0x2c284`(slot 0) `0x2c2d4`(slot 1)

## common::HidInputCallback

- typeinfo `0x420bb0` (class)
## common::HidInputCallback

- vtable `0x420b98` offset 0: `0x223d80`
- virtual functions: `0x223d80`(slot 0)

## common::HidInputThread

- typeinfo `0x35cbac` (si) : juce::Thread
## common::HidInputThread

- vtable `0x35cb40` offset 0: `0x2c3f8` `0x2c434` `0x2c18c`
- virtual functions: `0x2c18c`(slot 2) `0x2c3f8`(slot 0) `0x2c434`(slot 1)

## common::HidOutput

- typeinfo `0x35ccac` (class)
## common::HidOutput

- vtable `0x35cc40` offset 0: `0x2c570` `0x2c5c0`
- virtual functions: `0x2c570`(slot 0) `0x2c5c0`(slot 1)

## common::HidOutputMessage

- typeinfo `0x35cbd8` (si) : common::CommonMessage
## common::HidOutputMessage

- vtable `0x35cbe8` offset 0: `0x2c7cc` `0x2c814`
- virtual functions: `0x2c7cc`(slot 0) `0x2c814`(slot 1)

## common::HidOutputThread

- typeinfo `0x35cc74` (vmi) : juce::Thread, common::CommonMessageQueue
## common::HidOutputThread

- vtable `0x35cc18` offset 0: `0x2c790` `0x2c86c` `0x2c478`
- vtable `0x35cc2c` offset -60: `0x2c788` `0x2c864`
- virtual functions: `0x2c478`(slot 2) `0x2c788`(slot 0) `0x2c790`(slot 0) `0x2c864`(slot 1) `0x2c86c`(slot 1)

## common::LocalInputStream

- typeinfo `0x35d66c` (si) : juce::InputStream
## common::LocalInputStream

- vtable `0x35d5d0` offset 0: `0x37bc8` `0x37c24`
- virtual functions: `0x37bc8`(slot 0) `0x37c24`(slot 1)

## common::PageBufferedInputStream

- typeinfo `0x35d73c` (vmi) : juce::InputStream, juce::Thread
## common::PageBufferedInputStream

- vtable `0x35d680` offset 0: `0x37ed4` `0x37fd0` `0x37dbc` `0x37e10` `0x37fec` `0x2e6ac8` `0x2e6af8` `0x2e6b14`
- vtable `0x35d704` offset -4: `0x37ecc` `0x37fc8` `0x38e2c`
- virtual functions: `0x37dbc`(slot 2) `0x37e10`(slot 3) `0x37ecc`(slot 0) `0x37ed4`(slot 0) `0x37fc8`(slot 1) `0x37fd0`(slot 1) `0x37fec`(slot 4) `0x38e2c`(slot 2)

## common::PcmReader

- typeinfo `0x35dc04` (vmi) : juce::Thread, common::AbstractReader, common::FileReadCallback
## common::PcmReader

- vtable `0x35db18` offset 0: `0x3975c` `0x3998c` `0x3c3bc` `0x39a70` `0x399b0` `0x39d64` `0x39718` `0x3cedc` `0x39560` `0x395a4` `0x3b664` `0x394b0` `0x394c8`
- vtable `0x35dbd0` offset -92: `0x3974c` `0x3997c` `0x394c0`
- virtual functions: `0x394b0`(slot 11) `0x394c0`(slot 2) `0x394c8`(slot 12) `0x39560`(slot 8) `0x395a4`(slot 9) `0x39718`(slot 6) `0x3974c`(slot 0) `0x3975c`(slot 0) `0x3997c`(slot 1) `0x3998c`(slot 1) `0x399b0`(slot 4) `0x39a70`(slot 3) `0x39d64`(slot 5) `0x3b664`(slot 10) `0x3c3bc`(slot 2) `0x3cedc`(slot 7)

## common::PoolMessageQueue

- typeinfo `0x35cdcc` (si) : common::CommonMessageQueue
## common::PoolMessageQueue

- vtable `0x35cda0` offset 0: `0x2ccfc`
- virtual functions: `0x2ccfc`(slot 0)

## common::ReaderCallback

- typeinfo `0x37a878` (class)
## common::ReaderCallback

- vtable `0x37a770` offset 0: `0x788f0`
- virtual functions: `0x788f0`(slot 0)

## common::ReaderOwner

- typeinfo `0x35da9c` (class)
## common::ReaderOwner

- vtable `0x35d9f0` offset 0: `0x3d3b0`
- virtual functions: `0x3d3b0`(slot 0)

## common::RemoteInputStream

- typeinfo `0x35d958` (si) : juce::InputStream
## common::RemoteInputStream

- vtable `0x35d8b8` offset 0: `0x391c0` `0x3921c`
- virtual functions: `0x391c0`(slot 0) `0x3921c`(slot 1)

## common::SampleRateConverter

- typeinfo `0x35dd70` (class)
## common::SampleRateConverter

- vtable `0x35dd40` offset 0: `0x3ec30` `0x3ec98`
- virtual functions: `0x3ec30`(slot 0) `0x3ec98`(slot 1)

## common::SharedMemory

- typeinfo `0x35cd78` (si) : juce::Timer
## common::SharedMemory

- vtable `0x35cd48` offset 0: `0x2cba8` `0x2cbe8` `0x2cb94`
- virtual functions: `0x2cb94`(slot 2) `0x2cba8`(slot 0) `0x2cbe8`(slot 1)

## db::CmnInfo

- typeinfo `0x39f628` (si) : juce::DeletedAtShutdown
## db::CmnInfo

- vtable `0x39f5e0` offset 0: `0xea070` `0xea358`
- virtual functions: `0xea070`(slot 0) `0xea358`(slot 1)

## db::DbCallBack

- typeinfo `0x39f6e8` (class)
## db::DbCallBack


## db::DbDisplayTest

- typeinfo `0x39f6e0` (class)
## db::DbDisplayTest


## db::DbIF

- typeinfo `0x39f60c` (si) : juce::DeletedAtShutdown
## db::DbIF

- vtable `0x39f5f0` offset 0: `0xea0a8` `0xea398`
- virtual functions: `0xea0a8`(slot 0) `0xea398`(slot 1)

## db::DbTest

- typeinfo `0x39f820` (vmi) : juce::DeletedAtShutdown, db::DbDisplayTest, db::DbCallBack
## db::DbTest

- vtable `0x39f720` offset 0: `0xec774` `0xec9d8` `0xec59c` `0xec37c` `0xecbf4` `0xeca50` `0xec548` `0xed310` `0xed170` `0xecff0` `0xf0d24` `0xec390` `0xec498` `0xec6b8` `0xec468` `0xec650` `0xec3a4` `0xec3b8` `0xec3cc` `0xec3e0` `0xec404` `0xec418` `0xec454` `0xec42c` `0xec440`
- vtable `0x39f79c` offset -1048: `0xec760` `0xec9c4` `0xec590` `0xec370` `0xecbe8` `0xeca44` `0xec53c` `0xed304` `0xed164` `0xecfe4` `0xf0d18` `0xec384` `0xec48c` `0xec6ac` `0xec45c` `0xec644` `0xec398` `0xec3ac` `0xec3c0` `0xec3d4` `0xec3f8` `0xec40c` `0xec448` `0xec420` `0xec434`
- virtual functions: `0xec370`(slot 3) `0xec37c`(slot 3) `0xec384`(slot 11) `0xec390`(slot 11) `0xec398`(slot 16) `0xec3a4`(slot 16) `0xec3ac`(slot 17) `0xec3b8`(slot 17) `0xec3c0`(slot 18) `0xec3cc`(slot 18) `0xec3d4`(slot 19) `0xec3e0`(slot 19) `0xec3f8`(slot 20) `0xec404`(slot 20) `0xec40c`(slot 21) `0xec418`(slot 21) `0xec420`(slot 23) `0xec42c`(slot 23) `0xec434`(slot 24) `0xec440`(slot 24) `0xec448`(slot 22) `0xec454`(slot 22) `0xec45c`(slot 14) `0xec468`(slot 14) `0xec48c`(slot 12) `0xec498`(slot 12) `0xec53c`(slot 6) `0xec548`(slot 6) `0xec590`(slot 2) `0xec59c`(slot 2) `0xec644`(slot 15) `0xec650`(slot 15) `0xec6ac`(slot 13) `0xec6b8`(slot 13) `0xec760`(slot 0) `0xec774`(slot 0) `0xec9c4`(slot 1) `0xec9d8`(slot 1) `0xeca44`(slot 5) `0xeca50`(slot 5) `0xecbe8`(slot 4) `0xecbf4`(slot 4) `0xecfe4`(slot 9) `0xecff0`(slot 9) `0xed164`(slot 8) `0xed170`(slot 8) `0xed304`(slot 7) `0xed310`(slot 7) `0xf0d18`(slot 10) `0xf0d24`(slot 10)

## djengine::DjEngineIF

- typeinfo `0x375388` (si) : juce::AudioIODeviceCallback
## djengine::DjEngineIF

- vtable `0x375308` offset 0: `0x4fcc4` `0x4fe00` `0x506b0` `0x50558` `0x4fe1c`
- virtual functions: `0x4fcc4`(slot 0) `0x4fe00`(slot 1) `0x4fe1c`(slot 4) `0x50558`(slot 3) `0x506b0`(slot 2)

## djengine::EngineCB

- typeinfo `0x41f22c` (class)
## djengine::EngineCB

- vtable `0x41f1c0` offset 0: `0x20e8ac`
- virtual functions: `0x20e8ac`(slot 0)

## dsp::AbstractIIRFilter

- typeinfo `0x376c78` (class)
## dsp::AbstractIIRFilter

- vtable `0x376c48` offset 0: `0x632b8`
- virtual functions: `0x632b8`(slot 0)

## dsp::AbstractSamplingRateConverter

- typeinfo `0x376bd8` (class)
## dsp::AbstractSamplingRateConverter


## dsp::BpmWaveDataProvider

- typeinfo `0x3791b0` (class)
## dsp::BpmWaveDataProvider

- vtable `0x3791a0` offset 0: `0x67128`
- virtual functions: `0x67128`(slot 0)

## dsp::BpmWaveDetectManager

- typeinfo `0x374af0` (vmi) : juce::DeletedAtShutdown, juce::Thread, common::PoolMessageQueue
## dsp::BpmWaveDetectManager

- vtable `0x374a98` offset 0: `0x42250` `0x423f0` `0x42f7c`
- vtable `0x374ac0` offset -64: `0x42240` `0x423e0`
- virtual functions: `0x42240`(slot 0) `0x42250`(slot 0) `0x423e0`(slot 1) `0x423f0`(slot 1) `0x42f7c`(slot 2)

## dsp::LagrangeSRC

- typeinfo `0x376c3c` (si) : dsp::AbstractSamplingRateConverter
## dsp::LagrangeSRC


## dsp::SimpleCrossFade

- typeinfo `0x380810` (si) : dsp::TimeStretch
## dsp::SimpleCrossFade


## dsp::TimeStretch

- typeinfo `0x37b580` (class)
## dsp::TimeStretch

- vtable `0x37b550` offset 0: `0x7e7a8` `0x7e7dc` `0xecc4` `0xecc4` `0xecc4` `0x7e790` `0xecc4` `0xecc4` `0x7e7a4`
- virtual functions: `0xecc4`(slot 2) `0x7e790`(slot 5) `0x7e7a4`(slot 8) `0x7e7a8`(slot 0) `0x7e7dc`(slot 1)

## dsp::TimeStretchFGPR

- typeinfo `0x380738` (vmi) : dsp::TimeStretch, common::PoolMessageQueue, juce::Thread
## dsp::TimeStretchFGPR

- vtable `0x3806b8` offset 0: `0x92ab4` `0x92cac` `0x96da4` `0x965b0` `0x96f38` `0x7e790` `0x92a78` `0x923f8`
- vtable `0x3806f8` offset -152: `0x92aa4` `0x92c9c` `0x95080`
- virtual functions: `0x923f8`(slot 7) `0x92a78`(slot 6) `0x92aa4`(slot 0) `0x92ab4`(slot 0) `0x92c9c`(slot 1) `0x92cac`(slot 1) `0x95080`(slot 2) `0x965b0`(slot 3) `0x96da4`(slot 2) `0x96f38`(slot 4)

## dsp::TimeStretchScan

- typeinfo `0x37b688` (si) : dsp::TimeStretch
## dsp::TimeStretchScan

- vtable `0x37b640` offset 0: `0x7e8e4` `0x7e918` `0x7e8b0` `0x7e818`
- virtual functions: `0x7e818`(slot 3) `0x7e8b0`(slot 2) `0x7e8e4`(slot 0) `0x7e918`(slot 1)

## dsp::TimeStretchScratch

- typeinfo `0x37b6e4` (si) : dsp::TimeStretch
## dsp::TimeStretchScratch

- vtable `0x37b698` offset 0: `0x7e998` `0x7ea28`
- virtual functions: `0x7e998`(slot 0) `0x7ea28`(slot 1)

## dsp::firstOrder_IIRFilter

- typeinfo `0x376d50` (si) : dsp::AbstractIIRFilter
## dsp::firstOrder_IIRFilter

- vtable `0x376ca0` offset 0: `0x627c0` `0x62878`
- virtual functions: `0x627c0`(slot 0) `0x62878`(slot 1)

## dsp::secondOrder_IIRFilter

- typeinfo `0x376d20` (si) : dsp::AbstractIIRFilter
## dsp::secondOrder_IIRFilter

- vtable `0x376cd0` offset 0: `0x62894` `0x6294c`
- virtual functions: `0x62894`(slot 0) `0x6294c`(slot 1)

## juce::ALSAAudioIODevice

- typeinfo `0x4303e0` (si) : juce::AudioIODevice
## juce::ALSAAudioIODevice

- vtable `0x430358` offset 0: `0x301d10` `0x302350`
- virtual functions: `0x301d10`(slot 0) `0x302350`(slot 1)

## juce::ALSAAudioIODeviceType

- typeinfo `0x430408` (si) : juce::AudioIODeviceType
## juce::ALSAAudioIODeviceType

- vtable `0x430330` offset 0: `0x303604` `0x301df0`
- virtual functions: `0x301df0`(slot 1) `0x303604`(slot 0)

## juce::ALSAThread

- typeinfo `0x430414` (si) : juce::Thread
## juce::ALSAThread

- vtable `0x4303c8` offset 0: `0x302664` `0x302438` `0x303814`
- virtual functions: `0x302438`(slot 1) `0x302664`(slot 0) `0x303814`(slot 2)

## juce::ActionListenerList

- typeinfo `0x430238` (si) : juce::MessageListener
## juce::ActionListenerList

- vtable `0x430208` offset 0: `0x2fb8b8` `0x2fb8f8` `0x2fb914`
- virtual functions: `0x2fb8b8`(slot 0) `0x2fb8f8`(slot 1) `0x2fb914`(slot 2)

## juce::ActionMessage

- typeinfo `0x4301e0` (si) : juce::Message
## juce::ActionMessage

- vtable `0x4301d0` offset 0: `0x2fbeb8`
- virtual functions: `0x2fbeb8`(slot 0)

## juce::AsyncUpdater

- typeinfo `0x434834` (class)
## juce::AsyncUpdater

- vtable `0x4347d0` offset 0: `0x311d68` `0x311d94` `0xecc4`
- virtual functions: `0x311d68`(slot 0) `0x311d94`(slot 1)

## juce::AsyncUpdater::AsyncUpdaterInternal

- typeinfo `0x434810` (si) : juce::MessageListener
## juce::AsyncUpdater::AsyncUpdaterInternal

- vtable `0x4347b8` offset 0: `0x311e68`
- virtual functions: `0x311e68`(slot 0)

## juce::AudioDeviceManager

- typeinfo `0x42fd58` (si) : juce::ChangeBroadcaster
## juce::AudioDeviceManager

- vtable `0x42fcd8` offset 0: `0x2f90f8` `0x2f95c0` `0x2f5ac0`
- virtual functions: `0x2f5ac0`(slot 2) `0x2f90f8`(slot 0) `0x2f95c0`(slot 1)

## juce::AudioDeviceManager::CallbackHandler

- typeinfo `0x42fd1c` (vmi) : juce::AudioIODeviceCallback, juce::MidiInputCallback
## juce::AudioDeviceManager::CallbackHandler

- vtable `0x42fc98` offset 0: `0x2f95e8` `0x2f960c` `0x2f5a50` `0x2f5a94` `0x2f7770` `0x2f77f8` `0x2f8110`
- vtable `0x42fcbc` offset -4: `0x2f95e0` `0x2f9604` `0x2f8108`
- virtual functions: `0x2f5a50`(slot 2) `0x2f5a94`(slot 3) `0x2f7770`(slot 4) `0x2f77f8`(slot 5) `0x2f8108`(slot 2) `0x2f8110`(slot 6) `0x2f95e0`(slot 0) `0x2f95e8`(slot 0) `0x2f9604`(slot 1) `0x2f960c`(slot 1)

## juce::AudioFormat

- typeinfo `0x4346c0` (class)
## juce::AudioFormat

- vtable `0x4345f8` offset 0: `0x310a18` `0x310a4c` `0x3109b4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0x310998` `0x3109a0` `0xecc4` `0xecc4`
- virtual functions: `0x310998`(slot 7) `0x3109a0`(slot 8) `0x3109b4`(slot 2) `0x310a18`(slot 0) `0x310a4c`(slot 1)

## juce::AudioFormatReader

- typeinfo `0x43467c` (class)
## juce::AudioFormatReader

- vtable `0x434648` offset 0: `0x310acc` `0x310b24` `0x310d40` `0xecc4`
- virtual functions: `0x310acc`(slot 0) `0x310b24`(slot 1) `0x310d40`(slot 2)

## juce::AudioFormatWriter

- typeinfo `0x4346a0` (class)
## juce::AudioFormatWriter

- vtable `0x434630` offset 0: `0x310a68` `0x310ab0` `0xecc4`
- virtual functions: `0x310a68`(slot 0) `0x310ab0`(slot 1)

## juce::AudioIODevice

- typeinfo `0x4347ac` (class)
## juce::AudioIODevice

- vtable `0x434728` offset 0: `0x311cc4` `0x311cec` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4`
- virtual functions: `0x311cc4`(slot 0) `0x311cec`(slot 1)

## juce::AudioIODeviceCallback

- typeinfo `0x3752e0` (class)
## juce::AudioIODeviceCallback


## juce::AudioIODeviceType

- typeinfo `0x43471c` (class)
## juce::AudioIODeviceType

- vtable `0x4346d8` offset 0: `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0x311c58` `0x311c78`
- virtual functions: `0x311c58`(slot 6) `0x311c78`(slot 7)

## juce::AudioSampleBuffer

- typeinfo `0x4345ec` (class)
## juce::AudioSampleBuffer

- vtable `0x4345c0` offset 0: `0x30fa38`
- virtual functions: `0x30fa38`(slot 0)

## juce::BufferedInputStream

- typeinfo `0x42e158` (si) : juce::InputStream
## juce::BufferedInputStream

- vtable `0x42e0b8` offset 0: `0x2e66b8` `0x2e670c` `0x2e6568` `0x2e65bc` `0x2e6950` `0x2e6ac8` `0x2e6af8` `0x2e6b14`
- virtual functions: `0x2e6568`(slot 2) `0x2e65bc`(slot 3) `0x2e66b8`(slot 0) `0x2e670c`(slot 1) `0x2e6950`(slot 4) `0x2e6ac8`(slot 5) `0x2e6af8`(slot 6) `0x2e6b14`(slot 7)

## juce::CallbackMessage

- typeinfo `0x42ffa4` (si) : juce::Message
## juce::CallbackMessage

- vtable `0x42ff90` offset 0: `0x2f97e0`
- virtual functions: `0x2f97e0`(slot 0)

## juce::ChangeBroadcaster

- typeinfo `0x4300a4` (class)
## juce::ChangeBroadcaster

- vtable `0x430078` offset 0: `0x2fa828` `0x2fa848`
- virtual functions: `0x2fa828`(slot 0) `0x2fa848`(slot 1)

## juce::ChangeListenerList

- typeinfo `0x434870` (si) : juce::MessageListener
## juce::ChangeListenerList

- vtable `0x434840` offset 0: `0x311eb0` `0x311ef0` `0x3124a0`
- virtual functions: `0x311eb0`(slot 0) `0x311ef0`(slot 1) `0x3124a0`(slot 2)

## juce::DeletedAtShutdown

- typeinfo `0x430324` (class)
## juce::DeletedAtShutdown

- vtable `0x4302f8` offset 0: `0x2fccd8` `0x2fce04`
- virtual functions: `0x2fccd8`(slot 0) `0x2fce04`(slot 1)

## juce::FileInputSource

- typeinfo `0x430d10` (si) : juce::InputSource
## juce::FileInputSource

- vtable `0x430cd8` offset 0: `0x306c3c` `0x306c68` `0x306bec` `0x306bf4` `0x306bd8`
- virtual functions: `0x306bd8`(slot 4) `0x306bec`(slot 2) `0x306bf4`(slot 3) `0x306c3c`(slot 0) `0x306c68`(slot 1)

## juce::FileInputStream

- typeinfo `0x42e094` (si) : juce::InputStream
## juce::FileInputStream

- vtable `0x42dff8` offset 0: `0x2e53c4` `0x2e5410`
- virtual functions: `0x2e53c4`(slot 0) `0x2e5410`(slot 1)

## juce::FileOutputStream

- typeinfo `0x42dfa4` (si) : juce::OutputStream
## juce::FileOutputStream

- vtable `0x42df28` offset 0: `0x2e2498` `0x2e24f4` `0x2e2408` `0x2e243c` `0x2e2324` `0x2e2334` `0x2e716c` `0x2e7158`
- virtual functions: `0x2e2324`(slot 4) `0x2e2334`(slot 5) `0x2e2408`(slot 2) `0x2e243c`(slot 3) `0x2e2498`(slot 0) `0x2e24f4`(slot 1)

## juce::GZIPCompressorOutputStream

- typeinfo `0x430c84` (si) : juce::OutputStream
## juce::GZIPCompressorOutputStream

- vtable `0x430c00` offset 0: `0x306ad0` `0x306b80` `0x306918` `0x3067d4` `0x3067bc` `0x3068c4` `0x2e716c` `0x2e7158`
- virtual functions: `0x3067bc`(slot 4) `0x3067d4`(slot 3) `0x3068c4`(slot 5) `0x306918`(slot 2) `0x306ad0`(slot 0) `0x306b80`(slot 1)

## juce::GZIPDecompressorInputStream

- typeinfo `0x43429c` (si) : juce::InputStream
## juce::GZIPDecompressorInputStream

- vtable `0x4332a0` offset 0: `0x30a560` `0x30a604`
- virtual functions: `0x30a560`(slot 0) `0x30a604`(slot 1)

## juce::InputSource

- typeinfo `0x430cb8` (class)
## juce::InputSource

- vtable `0x430c98` offset 0: `0x306cb4`
- virtual functions: `0x306cb4`(slot 0)

## juce::InputStream

- typeinfo `0x42e200` (class)
## juce::InputStream

- vtable `0x42e168` offset 0: `0x2e7118`
- virtual functions: `0x2e7118`(slot 0)

## juce::InternalTimerThread

- typeinfo `0x430108` (vmi) : juce::Thread, juce::MessageListener, juce::DeletedAtShutdown, juce::AsyncUpdater
## juce::InternalTimerThread

- vtable `0x4300b0` offset 0: `0x2faea0` `0x2fb1a4` `0x2faf8c` `0x2fb290` `0x2faf84`
- vtable `0x4300f0` offset -68: `0x2fae88` `0x2fb18c` `0x2faf7c`
- virtual functions: `0x2fae88`(slot 0) `0x2faea0`(slot 0) `0x2faf7c`(slot 2) `0x2faf84`(slot 4) `0x2faf8c`(slot 2) `0x2fb18c`(slot 1) `0x2fb1a4`(slot 1) `0x2fb290`(slot 3)

## juce::Logger

- typeinfo `0x4309c4` (class)
## juce::Logger

- vtable `0x4309a0` offset 0: `0x304e70`
- virtual functions: `0x304e70`(slot 0)

## juce::MemoryOutputStream

- typeinfo `0x4345b4` (si) : juce::OutputStream
## juce::MemoryOutputStream

- vtable `0x434538` offset 0: `0x30f890` `0x30f8d4` `0x30f874` `0x30f788` `0x30fa28` `0x30f7c8` `0x2e716c` `0x2e7158`
- virtual functions: `0x30f788`(slot 3) `0x30f7c8`(slot 5) `0x30f874`(slot 2) `0x30f890`(slot 0) `0x30f8d4`(slot 1) `0x30fa28`(slot 4)

## juce::Message

- typeinfo `0x42fff0` (class)
## juce::Message

- vtable `0x42ffd0` offset 0: `0x2fa264`
- virtual functions: `0x2fa264`(slot 0)

## juce::MessageListener

- typeinfo `0x4301c8` (class)
## juce::MessageListener

- vtable `0x430198` offset 0: `0x2fb3e4` `0x2fb544` `0xecc4`
- virtual functions: `0x2fb3e4`(slot 0) `0x2fb544`(slot 1)

## juce::MessageManagerLock::BlockingMessage

- typeinfo `0x42ff24` (si) : juce::CallbackMessage
## juce::MessageManagerLock::BlockingMessage

- vtable `0x42ff00` offset 0: `0x2fa1dc` `0x2fa14c` `0x2fa0b4`
- virtual functions: `0x2fa0b4`(slot 2) `0x2fa14c`(slot 1) `0x2fa1dc`(slot 0)

## juce::MessageManagerLock::SharedEvents

- typeinfo `0x42ff18` (si) : juce::ReferenceCountedObject
## juce::MessageManagerLock::SharedEvents


## juce::MidiInput

- typeinfo `0x4305c4` (class)
## juce::MidiInput

- vtable `0x430498` offset 0: `0x2fd434` `0x2fd480` `0x301ac0` `0x301e80` `0x2fd49c` `0x2fd428`
- virtual functions: `0x2fd428`(slot 5) `0x2fd434`(slot 0) `0x2fd480`(slot 1) `0x2fd49c`(slot 4) `0x301ac0`(slot 2) `0x301e80`(slot 3)

## juce::MidiInputCallback

- typeinfo `0x420e60` (class)
## juce::MidiInputCallback

- vtable `0x420e30` offset 0: `0x226c40`
- virtual functions: `0x226c40`(slot 0)

## juce::MidiInputThread

- typeinfo `0x43043c` (si) : juce::Thread
## juce::MidiInputThread

- vtable `0x4303f0` offset 0: `0x301ad8` `0x301e88` `0x301b10`
- virtual functions: `0x301ad8`(slot 0) `0x301b10`(slot 2) `0x301e88`(slot 1)

## juce::MidiOutput

- typeinfo `0x430598` (vmi) : juce::Thread
## juce::MidiOutput

- vtable `0x4304e0` offset 0: `0x2fdb10` `0x2fdb74` `0x311b4c` `0x2fd4a4`
- virtual functions: `0x2fd4a4`(slot 3) `0x2fdb10`(slot 0) `0x2fdb74`(slot 1) `0x311b4c`(slot 2)

## juce::MultiTimer

- typeinfo `0x430070` (class)
## juce::MultiTimer

- vtable `0x430048` offset 0: `0x2fa5dc` `0x2fa718` `0xecc4`
- virtual functions: `0x2fa5dc`(slot 0) `0x2fa718`(slot 1)

## juce::MultiTimer::MultiTimerCallback

- typeinfo `0x430010` (si) : juce::Timer
## juce::MultiTimer::MultiTimerCallback

- vtable `0x42fff8` offset 0: `0x2fa754`
- virtual functions: `0x2fa754`(slot 0)

## juce::OutputStream

- typeinfo `0x42e280` (class)
## juce::OutputStream

- vtable `0x42e208` offset 0: `0x2e7148` `0x2e74ac` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0x2e716c` `0x2e7158`
- virtual functions: `0x2e7148`(slot 0) `0x2e7158`(slot 7) `0x2e716c`(slot 6) `0x2e74ac`(slot 1)

## juce::PropertiesFile

- typeinfo `0x43029c` (vmi) : juce::PropertySet, juce::ChangeBroadcaster, juce::Timer
## juce::PropertiesFile

- vtable `0x430248` offset 0: `0x2fcc04` `0x2fcc90` `0x2fcba4` `0x2fcbf0`
- vtable `0x430270` offset -116: `0x2fcbf4` `0x2fcc80` `0x2fcbe8`
- virtual functions: `0x2fcba4`(slot 2) `0x2fcbe8`(slot 2) `0x2fcbf0`(slot 3) `0x2fcbf4`(slot 0) `0x2fcc04`(slot 0) `0x2fcc80`(slot 1) `0x2fcc90`(slot 1)

## juce::PropertySet

- typeinfo `0x42df14` (class)
## juce::PropertySet

- vtable `0x42dee8` offset 0: `0x2e17ac` `0x2e17d4`
- virtual functions: `0x2e17ac`(slot 0) `0x2e17d4`(slot 1)

## juce::ReferenceCountedObject

- typeinfo `0x422240` (class)
## juce::ReferenceCountedObject


## juce::SubregionStream

- typeinfo `0x430dbc` (si) : juce::InputStream
## juce::SubregionStream

- vtable `0x430d20` offset 0: `0x306d88` `0x306de0` `0x306ce4` `0x306dfc` `0x306e4c` `0x2e6ac8` `0x2e6af8` `0x2e6b14`
- virtual functions: `0x306ce4`(slot 2) `0x306d88`(slot 0) `0x306de0`(slot 1) `0x306dfc`(slot 3) `0x306e4c`(slot 4)

## juce::Thread

- typeinfo `0x42e60c` (class)
## juce::Thread

- vtable `0x42e5e8` offset 0: `0x2f3cb0` `0x2f3d18` `0xecc4`
- virtual functions: `0x2f3cb0`(slot 0) `0x2f3d18`(slot 1)

## juce::Timer

- typeinfo `0x43017c` (class)
## juce::Timer

- vtable `0x430158` offset 0: `0x2fae40`
- virtual functions: `0x2fae40`(slot 0)

## juce::WebInputStream

- typeinfo `0x430a50` (si) : juce::InputStream
## juce::WebInputStream

- vtable `0x4309d0` offset 0: `0x3065bc` `0x306748` `0x306628` `0x3065a4` `0x3066fc` `0x2e6ac8` `0x2e6af8` `0x2e6b14`
- virtual functions: `0x3065a4`(slot 3) `0x3065bc`(slot 0) `0x306628`(slot 2) `0x3066fc`(slot 4) `0x306748`(slot 1)

## mixerengine::AbstractEffector

- typeinfo `0x37f620` (class)
## mixerengine::AbstractEffector


## mixerengine::AbstractEqualizer

- typeinfo `0x3825c0` (si) : mixerengine::AbstractEffector
## mixerengine::AbstractEqualizer


## mixerengine::AbstractOutputDevice

- typeinfo `0x3792f0` (class)
## mixerengine::AbstractOutputDevice

- vtable `0x3792b0` offset 0: `0x673a8` `0x67434` `0xecc4`
- virtual functions: `0x673a8`(slot 0) `0x67434`(slot 1)

## mixerengine::AbstractWriter

- typeinfo `0x37a518` (vmi) : juce::Thread, common::PoolMessageQueue
## mixerengine::AbstractWriter

- vtable `0x37a4c8` offset 0: `0x68554` `0x68598` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4`
- vtable `0x37a504` offset -60: `0x6854c` `0x68590`
- virtual functions: `0x6854c`(slot 0) `0x68554`(slot 0) `0x68590`(slot 1) `0x68598`(slot 1)

## mixerengine::BeatEffect

- typeinfo `0x380afc` (si) : mixerengine::AbstractEffector
## mixerengine::BeatEffect

- vtable `0x380a60` offset 0: `0x9a3c4`
- virtual functions: `0x9a3c4`(slot 0)

## mixerengine::BeatEffectDelay

- typeinfo `0x380b8c` (si) : mixerengine::BpmQuantizeEffect
## mixerengine::BeatEffectDelay

- vtable `0x380b10` offset 0: `0x9a600` `0x9a698` `0x9a6b4` `0x99be0`
- virtual functions: `0x9a600`(slot 0) `0x9a698`(slot 1) `0x9a6b4`(slot 2)

## mixerengine::BeatEffectEcho

- typeinfo `0x380c78` (si) : mixerengine::BpmQuantizeEffect
## mixerengine::BeatEffectEcho

- vtable `0x380c00` offset 0: `0x9b0d8` `0x9b178` `0x9b194` `0x99be0`
- virtual functions: `0x9b0d8`(slot 0) `0x9b178`(slot 1) `0x9b194`(slot 2)

## mixerengine::BeatEffectFlanger

- typeinfo `0x380d24` (si) : mixerengine::QuantizedBeatEffect
## mixerengine::BeatEffectFlanger

- vtable `0x380ca8` offset 0: `0x9c018` `0x9c0cc` `0x9bc88` `0x99be0`
- virtual functions: `0x9bc88`(slot 2) `0x9c018`(slot 0) `0x9c0cc`(slot 1)

## mixerengine::BeatEffectOff

- typeinfo `0x380dd8` (si) : mixerengine::BeatEffect
## mixerengine::BeatEffectOff

- vtable `0x380d68` offset 0: `0x9c598`
- virtual functions: `0x9c598`(slot 0)

## mixerengine::BeatEffectPitch

- typeinfo `0x380e94` (si) : mixerengine::BeatEffect
## mixerengine::BeatEffectPitch

- vtable `0x380df0` offset 0: `0x9ca08` `0x9cafc` `0x9d7f4` `0x99be0`
- virtual functions: `0x9ca08`(slot 0) `0x9cafc`(slot 1) `0x9d7f4`(slot 2)

## mixerengine::BeatEffectReverb

- typeinfo `0x381fec` (si) : mixerengine::BeatEffect
## mixerengine::BeatEffectReverb

- vtable `0x380f08` offset 0: `0x9e0b8` `0x9e34c` `0x9effc` `0x99be0`
- virtual functions: `0x99be0`(slot 3) `0x9e0b8`(slot 0) `0x9e34c`(slot 1) `0x9effc`(slot 2)

## mixerengine::BeatEffectRoll

- typeinfo `0x3820a8` (si) : mixerengine::QuantizedRollEffect
## mixerengine::BeatEffectRoll

- vtable `0x382028` offset 0: `0x9fa44` `0x9fc30` `0xa03e8` `0x99be0`
- virtual functions: `0x9fa44`(slot 0) `0x9fc30`(slot 1) `0xa03e8`(slot 2)

## mixerengine::BeatEffectSpiral

- typeinfo `0x38226c` (si) : mixerengine::BpmQuantizeEffect
## mixerengine::BeatEffectSpiral

- vtable `0x382108` offset 0: `0xa0a80` `0xa0b94` `0xa14d8` `0x99be0`
- virtual functions: `0xa0a80`(slot 0) `0xa0b94`(slot 1) `0xa14d8`(slot 2)

## mixerengine::BeatEffectTrans

- typeinfo `0x38234c` (si) : mixerengine::QuantizedBeatEffect
## mixerengine::BeatEffectTrans

- vtable `0x3822d0` offset 0: `0xa1d00` `0xa1d44` `0xa1b24` `0x99be0`
- virtual functions: `0xa1b24`(slot 2) `0xa1d00`(slot 0) `0xa1d44`(slot 1)

## mixerengine::BoothMonitor

- typeinfo `0x37a3c8` (si) : mixerengine::AbstractOutputDevice
## mixerengine::BoothMonitor

- vtable `0x379390` offset 0: `0x67810` `0x67850` `0x67740`
- virtual functions: `0x67740`(slot 2) `0x67810`(slot 0) `0x67850`(slot 1)

## mixerengine::BpmQuantizeEffect

- typeinfo `0x3823f4` (si) : mixerengine::QuantizedBeatEffect
## mixerengine::BpmQuantizeEffect

- vtable `0x382378` offset 0: `0xa2758`
- virtual functions: `0xa2758`(slot 0)

## mixerengine::Compressor

- typeinfo `0x37f694` (si) : mixerengine::AbstractEffector
## mixerengine::Compressor

- vtable `0x37f650` offset 0: `0x85fbc` `0x8601c`
- virtual functions: `0x85fbc`(slot 0) `0x8601c`(slot 1)

## mixerengine::Equalizer

- typeinfo `0x38aaac` (si) : mixerengine::AbstractEqualizer
## mixerengine::Equalizer

- vtable `0x38a858` offset 0: `0xa4b40` `0xa4c40` `0xa4530`
- virtual functions: `0xa4530`(slot 2) `0xa4b40`(slot 0) `0xa4c40`(slot 1)

## mixerengine::HeadPhone

- typeinfo `0x37a424` (si) : mixerengine::AbstractOutputDevice
## mixerengine::HeadPhone

- vtable `0x37a3f0` offset 0: `0x67a60`
- virtual functions: `0x67a60`(slot 0)

## mixerengine::HeadphoneChannel

- typeinfo `0x377c74` (si) : mixerengine::OutputChannel
## mixerengine::HeadphoneChannel

- vtable `0x377c20` offset 0: `0x66088`
- virtual functions: `0x66088`(slot 0)

## mixerengine::InputChannel

- typeinfo `0x37f358` (si) : dsp::BpmWaveDataProvider
## mixerengine::InputChannel

- vtable `0x37baf0` offset 0: `0x82ea4` `0x83108` `0xecc4` `0x84598` `0x82d78`
- virtual functions: `0x82d78`(slot 4) `0x82ea4`(slot 0) `0x83108`(slot 1) `0x84598`(slot 3)

## mixerengine::Isolator

- typeinfo `0x38bfa4` (si) : mixerengine::AbstractEqualizer
## mixerengine::Isolator

- vtable `0x38bb00` offset 0: `0xa5478` `0xa5638` `0xa51a8`
- virtual functions: `0xa51a8`(slot 2) `0xa5478`(slot 0) `0xa5638`(slot 1)

## mixerengine::MasterOut

- typeinfo `0x37a4bc` (si) : mixerengine::AbstractOutputDevice
## mixerengine::MasterOut

- vtable `0x37a488` offset 0: `0x68408`
- virtual functions: `0x68408`(slot 0)

## mixerengine::MasterOutChannel

- typeinfo `0x3790f4` (vmi) : mixerengine::OutputChannel, juce::Timer
## mixerengine::MasterOutChannel

- vtable `0x377c80` offset 0: `0x66560` `0x6666c` `0x66328`
- vtable `0x377cb0` offset -40: `0x66558` `0x66664` `0x66d18`
- virtual functions: `0x66328`(slot 2) `0x66558`(slot 0) `0x66560`(slot 0) `0x66664`(slot 1) `0x6666c`(slot 1) `0x66d18`(slot 2)

## mixerengine::MicChannel

- typeinfo `0x37f44c` (si) : mixerengine::InputChannel
## mixerengine::MicChannel


## mixerengine::MixerChannel

- typeinfo `0x37f4f8` (si) : mixerengine::InputChannel
## mixerengine::MixerChannel

- vtable `0x37f488` offset 0: `0x84c94` `0x84dd8` `0x85bc0` `0x84cd4`
- virtual functions: `0x84c94`(slot 0) `0x84cd4`(slot 3) `0x84dd8`(slot 1) `0x85bc0`(slot 2)

## mixerengine::OutputChannel

- typeinfo `0x379228` (si) : dsp::BpmWaveDataProvider
## mixerengine::OutputChannel

- vtable `0x3791d8` offset 0: `0x66d40` `0x66e38` `0xecc4` `0x660f8` `0xecc4` `0xecc4` `0xecc4`
- virtual functions: `0x660f8`(slot 3) `0x66d40`(slot 0) `0x66e38`(slot 1)

## mixerengine::QuantizedBeatEffect

- typeinfo `0x3824e0` (si) : mixerengine::BeatEffect
## mixerengine::QuantizedBeatEffect

- vtable `0x382400` offset 0: `0xa3728`
- virtual functions: `0xa3728`(slot 0)

## mixerengine::QuantizedRollEffect

- typeinfo `0x382578` (si) : mixerengine::QuantizedBeatEffect
## mixerengine::QuantizedRollEffect

- vtable `0x3824f0` offset 0: `0xa44b8` `0xa44f0` `0xecc4` `0x99be0`
- virtual functions: `0xa44b8`(slot 0) `0xa44f0`(slot 1)

## mixerengine::SoundColorFx

- typeinfo `0x38ed20` (si) : mixerengine::AbstractEffector
## mixerengine::SoundColorFx

- vtable `0x38ecf0` offset 0: `0xa7528`
- virtual functions: `0xa7528`(slot 0)

## mixerengine::SoundColorFxCrush

- typeinfo `0x38fd24` (si) : mixerengine::SoundColorFx
## mixerengine::SoundColorFxCrush

- vtable `0x38ed50` offset 0: `0xa6d44` `0xa6dc4` `0xa7340` `0xa755c`
- virtual functions: `0xa6d44`(slot 0) `0xa6dc4`(slot 1) `0xa7340`(slot 2)

## mixerengine::SoundColorFxFilter

- typeinfo `0x3911cc` (si) : mixerengine::SoundColorFx
## mixerengine::SoundColorFxFilter

- vtable `0x38fd78` offset 0: `0xa75c4` `0xa762c` `0xa7a70` `0xa755c`
- virtual functions: `0xa75c4`(slot 0) `0xa762c`(slot 1) `0xa7a70`(slot 2)

## mixerengine::SoundColorFxGate

- typeinfo `0x391284` (si) : mixerengine::SoundColorFx
## mixerengine::SoundColorFxGate

- vtable `0x391200` offset 0: `0xa7be4` `0xa7d10` `0xa8a64` `0xa755c`
- virtual functions: `0xa755c`(slot 3) `0xa7be4`(slot 0) `0xa7d10`(slot 1) `0xa8a64`(slot 2)

## mixerengine::SoundColorFxNoise

- typeinfo `0x392b14` (si) : mixerengine::SoundColorFx
## mixerengine::SoundColorFxNoise

- vtable `0x3912c0` offset 0: `0xa8ce4` `0xa8d38` `0xa92ec` `0xa755c`
- virtual functions: `0xa8ce4`(slot 0) `0xa8d38`(slot 1) `0xa92ec`(slot 2)

## mixerengine::SoundColorFxOff

- typeinfo `0x392b94` (si) : mixerengine::SoundColorFx
## mixerengine::SoundColorFxOff


## mixerengine::TwoBandEqualizer

- typeinfo `0x38e89c` (si) : mixerengine::AbstractEqualizer
## mixerengine::TwoBandEqualizer

- vtable `0x38e840` offset 0: `0xa63c8` `0xa64b0` `0xa5ed8`
- virtual functions: `0xa5ed8`(slot 2) `0xa63c8`(slot 0) `0xa64b0`(slot 1)

## mixerengine::UsbChannel

- typeinfo `0x37f5dc` (si) : mixerengine::InputChannel
## mixerengine::UsbChannel


## mixerengine::WavWriter

- typeinfo `0x37a5d4` (si) : mixerengine::AbstractWriter
## mixerengine::WavWriter

- vtable `0x37a568` offset 0: `0x68dac` `0x68e9c` `0x69dd0` `0x6a164` `0x6a1cc` `0x686d0` `0x6860c` `0x69c60` `0x6866c` `0x6a160` `0x697fc` `0x685e0` `0x685e8`
- vtable `0x37a5a4` offset -60: `0x68da4` `0x68e94`
- virtual functions: `0x685e0`(slot 11) `0x685e8`(slot 12) `0x6860c`(slot 6) `0x6866c`(slot 8) `0x686d0`(slot 5) `0x68da4`(slot 0) `0x68dac`(slot 0) `0x68e94`(slot 1) `0x68e9c`(slot 1) `0x697fc`(slot 10) `0x69c60`(slot 7) `0x69dd0`(slot 2) `0x6a160`(slot 9) `0x6a164`(slot 3) `0x6a1cc`(slot 4)

## network::Autoip

- typeinfo `0x42cf0c` (vmi) : juce::Thread, common::CommonMessageQueue
## network::Autoip

- vtable `0x42ceb0` offset 0: `0x2cea9c` `0x2ceae0` `0x2ceb24`
- vtable `0x42cec4` offset -60: `0x2cea94` `0x2cead8`
- virtual functions: `0x2cea94`(slot 0) `0x2cea9c`(slot 0) `0x2cead8`(slot 1) `0x2ceae0`(slot 1) `0x2ceb24`(slot 2)

## network::CallbackUser

- typeinfo `0x42c2c8` (class)
## network::CallbackUser

- vtable `0x42c280` offset 0: `0xecc4`

## network::ClientSocket

- typeinfo `0x42dc94` (vmi) : juce::Thread, common::CommonMessageQueue
## network::ClientSocket

- vtable `0x42dc50` offset 0: `0x2dc2ac` `0x2dc388` `0x2dc8c8`
- vtable `0x42dc64` offset -60: `0x2dc2a4` `0x2dc380`
- virtual functions: `0x2dc2a4`(slot 0) `0x2dc2ac`(slot 0) `0x2dc380`(slot 1) `0x2dc388`(slot 1) `0x2dc8c8`(slot 2)

## network::Daemon

- typeinfo `0x42c93c` (class)
## network::Daemon

- vtable `0x42c900` offset 0: `0x2cc290` `0x2cc2c8` `0xecc4` `0xecc4` `0xecc4` `0xecc4` `0xecc4`
- virtual functions: `0x2cc290`(slot 0) `0x2cc2c8`(slot 1)

## network::Hostapd

- typeinfo `0x42c984` (si) : network::Daemon
## network::Hostapd

- vtable `0x42c948` offset 0: `0x2cc9d0`
- virtual functions: `0x2cc9d0`(slot 0)

## network::NetworkManager

- typeinfo `0x42c11c` (vmi) : juce::DeletedAtShutdown, network::ProDjLinkCallback, network::WirelessLanMonitor, juce::Thread, common::CommonMessageQueue
## network::NetworkManager

- vtable `0x42c018` offset 0: `0x2c10e8` `0x2c1390` `0x2c518c` `0x2c0f04` `0x2c0e0c` `0x2c0d14` `0x2c06cc` `0x2c0b9c` `0x2c0498` `0x2c0210` `0x2c0ae4` `0x2c0a2c` `0x2c0974` `0x2c08bc` `0x2c013c` `0x2c0ffc` `0x2c4840` `0x2c0368` `0x2c0270` `0x2c5d48`
- vtable `0x42c0ec` offset -168: `0x2c10c8` `0x2c1370`
- virtual functions: `0x2c013c`(slot 14) `0x2c0210`(slot 9) `0x2c0270`(slot 18) `0x2c0368`(slot 17) `0x2c0498`(slot 8) `0x2c06cc`(slot 6) `0x2c08bc`(slot 13) `0x2c0974`(slot 12) `0x2c0a2c`(slot 11) `0x2c0ae4`(slot 10) `0x2c0b9c`(slot 7) `0x2c0d14`(slot 5) `0x2c0e0c`(slot 4) `0x2c0f04`(slot 3) `0x2c0ffc`(slot 15) `0x2c10c8`(slot 0) `0x2c10e8`(slot 0) `0x2c1370`(slot 1) `0x2c1390`(slot 1) `0x2c4840`(slot 16) `0x2c518c`(slot 2) `0x2c5d48`(slot 19)

## network::OperatingManager

- typeinfo `0x42d360` (vmi) : juce::MultiTimer, network::UdpServerCallback
## network::OperatingManager

- vtable `0x42d308` offset 0: `0x2d28b4` `0x2d2954` `0x2d2970` `0x2d32d0`
- vtable `0x42d320` offset -40: `0x2d28ac` `0x2d294c` `0x2d32c8`
- virtual functions: `0x2d28ac`(slot 0) `0x2d28b4`(slot 0) `0x2d294c`(slot 1) `0x2d2954`(slot 1) `0x2d2970`(slot 2) `0x2d32c8`(slot 2) `0x2d32d0`(slot 3)

## network::OperatingManagerCallback

- typeinfo `0x42c2d0` (class)
## network::OperatingManagerCallback


## network::ProDjLink

- typeinfo `0x42c3b0` (vmi) : network::CallbackUser, network::OperatingManagerCallback
## network::ProDjLink

- vtable `0x42c320` offset 0: `0x2c6a2c` `0x2c6804` `0x2c68a8` `0x2c66c0` `0x2c6790` `0x2c65d0` `0x2c6738` `0x2c6600` `0x2c6620` `0x2c6640` `0x2c6660` `0x2c6680` `0x2c66a0`
- vtable `0x42c35c` offset -4: `0x2c67fc` `0x2c68a0` `0x2c66b8` `0x2c6788` `0x2c65c8` `0x2c6730` `0x2c65f8` `0x2c6618` `0x2c6638` `0x2c6658` `0x2c6678` `0x2c6698`
- virtual functions: `0x2c65c8`(slot 4) `0x2c65d0`(slot 5) `0x2c65f8`(slot 6) `0x2c6600`(slot 7) `0x2c6618`(slot 7) `0x2c6620`(slot 8) `0x2c6638`(slot 8) `0x2c6640`(slot 9) `0x2c6658`(slot 9) `0x2c6660`(slot 10) `0x2c6678`(slot 10) `0x2c6680`(slot 11) `0x2c6698`(slot 11) `0x2c66a0`(slot 12) `0x2c66b8`(slot 2) `0x2c66c0`(slot 3) `0x2c6730`(slot 5) `0x2c6738`(slot 6) `0x2c6788`(slot 3) `0x2c6790`(slot 4) `0x2c67fc`(slot 0) `0x2c6804`(slot 1) `0x2c68a0`(slot 1) `0x2c68a8`(slot 2) `0x2c6a2c`(slot 0)

## network::ProDjLinkCallback

- typeinfo `0x42bff0` (class)
## network::ProDjLinkCallback

- vtable `0x42bfa8` offset 0: `0x2c5e54`
- virtual functions: `0x2c5e54`(slot 0)

## network::Supplicant

- typeinfo `0x42d9f8` (si) : network::Daemon
## network::Supplicant

- vtable `0x42d9b8` offset 0: `0x2d9fa0`
- virtual functions: `0x2d9fa0`(slot 0)

## network::SystemManagementConnecting

- typeinfo `0x42d580` (si) : network::SystemManagementState
## network::SystemManagementConnecting

- vtable `0x42d4f8` offset 0: `0x2d4830`
- virtual functions: `0x2d4830`(slot 0)

## network::SystemManagementDiscovery

- typeinfo `0x42d250` (si) : network::SystemManagementState
## network::SystemManagementDiscovery

- vtable `0x42d208` offset 0: `0x2d1548`
- virtual functions: `0x2d1548`(slot 0)

## network::SystemManagementInitialize

- typeinfo `0x42d2c0` (si) : network::SystemManagementState
## network::SystemManagementInitialize

- vtable `0x42d270` offset 0: `0x2d17fc`
- virtual functions: `0x2d17fc`(slot 0)

## network::SystemManagementLinkStop

- typeinfo `0x42d120` (si) : network::SystemManagementState
## network::SystemManagementLinkStop

- vtable `0x42d0d8` offset 0: `0x2d093c`
- virtual functions: `0x2d093c`(slot 0)

## network::SystemManagementSettingId

- typeinfo `0x42d1f0` (si) : network::SystemManagementState
## network::SystemManagementSettingId

- vtable `0x42d1a0` offset 0: `0x2d11e4`
- virtual functions: `0x2d11e4`(slot 0)

## network::SystemManagementState

- typeinfo `0x42d76c` (class)
## network::SystemManagementState

- vtable `0x42d728` offset 0: `0x2d73f0`
- virtual functions: `0x2d73f0`(slot 0)

## network::SystemManagementTimeServer

- typeinfo `0x42d180` (si) : network::SystemManagementState
## network::SystemManagementTimeServer

- vtable `0x42d138` offset 0: `0x2d0d08`
- virtual functions: `0x2d0d08`(slot 0)

## network::SystemManager

- typeinfo `0x42c47c` (vmi) : juce::Timer, network::UdpServerCallback
## network::SystemManager

- vtable `0x42c430` offset 0: `0x2c7300` `0x2c7420` `0x2c7780` `0x2c7948`
- vtable `0x42c448` offset -20: `0x2c72f8` `0x2c7418` `0x2c7940`
- virtual functions: `0x2c72f8`(slot 0) `0x2c7300`(slot 0) `0x2c7418`(slot 1) `0x2c7420`(slot 1) `0x2c7780`(slot 2) `0x2c7940`(slot 2) `0x2c7948`(slot 3)

## network::Udhcpc

- typeinfo `0x42dbf4` (si) : network::Daemon
## network::Udhcpc

- vtable `0x42dbb8` offset 0: `0x2da300`
- virtual functions: `0x2da300`(slot 0)

## network::Udhcpd

- typeinfo `0x42c774` (si) : network::Daemon
## network::Udhcpd

- vtable `0x42c738` offset 0: `0x2cb420`
- virtual functions: `0x2cb420`(slot 0)

## network::UdpServer

- typeinfo `0x42c4d0` (si) : juce::Thread
## network::UdpServer

- vtable `0x42c4a0` offset 0: `0x2c7c78` `0x2c7cf8` `0x2c7a6c`
- virtual functions: `0x2c7a6c`(slot 2) `0x2c7c78`(slot 0) `0x2c7cf8`(slot 1)

## network::UdpServerCallback

- typeinfo `0x42c408` (class)
## network::UdpServerCallback

- vtable `0x42c3f0` offset 0: `0x2c7a3c`
- virtual functions: `0x2c7a3c`(slot 0)

## network::WirelessLanMonitor

- typeinfo `0x42bf48` (vmi) : juce::Timer
## network::WirelessLanMonitor

- vtable `0x42bec8` offset 0: `0x2be9c4` `0x2beaa4` `0x2be5a0` `0xecc4` `0xecc4` `0xecc4` `0xecc4`
- virtual functions: `0x2be5a0`(slot 2) `0x2be9c4`(slot 0) `0x2beaa4`(slot 1)

## network::Wps

- typeinfo `0x42d070` (vmi) : juce::Thread, common::CommonMessageQueue
## network::Wps

- vtable `0x42d038` offset 0: `0x2d02ac` `0x2d0564` `0x2d0314`
- vtable `0x42d04c` offset -60: `0x2d02a4` `0x2d055c`
- virtual functions: `0x2d02a4`(slot 0) `0x2d02ac`(slot 0) `0x2d0314`(slot 2) `0x2d055c`(slot 1) `0x2d0564`(slot 1)

## network::WpsCancel

- typeinfo `0x42d0a8` (vmi) : juce::Thread, common::CommonMessageQueue
## network::WpsCancel

- vtable `0x42d010` offset 0: `0x2d023c` `0x2d04ec` `0x2d0130`
- vtable `0x42d024` offset -60: `0x2d0234` `0x2d04e4`
- virtual functions: `0x2d0130`(slot 2) `0x2d0234`(slot 0) `0x2d023c`(slot 0) `0x2d04e4`(slot 1) `0x2d04ec`(slot 1)

## playengine::AbstractInputDevice

- typeinfo `0x37a6b8` (si) : dsp::BpmWaveDataProvider
## playengine::AbstractInputDevice


## playengine::AttCallback

- typeinfo `0x37a880` (class)
## playengine::AttCallback


## playengine::AudiblePause

- typeinfo `0x37f728` (vmi) : playengine::JogPulseReceiver, playengine::LoopCallback
## playengine::AudiblePause

- vtable `0x37f6d8` offset 0: `0x873b8` `0x873dc` `0x87394` `0x86e30`
- vtable `0x37f6f0` offset -8: `0x873b0` `0x873d4` `0x86e28`
- virtual functions: `0x86e28`(slot 2) `0x86e30`(slot 3) `0x87394`(slot 2) `0x873b0`(slot 0) `0x873b8`(slot 0) `0x873d4`(slot 1) `0x873dc`(slot 1)

## playengine::BackCueACB

- typeinfo `0x37a888` (si) : playengine::AttCallback
## playengine::BackCueACB


## playengine::BeatSyncACB

- typeinfo `0x37a8a0` (si) : playengine::AttCallback
## playengine::BeatSyncACB


## playengine::BpmSync

- typeinfo `0x374f08` (si) : playengine::Sync
## playengine::BpmSync

- vtable `0x374ee8` offset 0: `0x4af60` `0x4af98`
- virtual functions: `0x4af60`(slot 0) `0x4af98`(slot 1)

## playengine::ExtIn

- typeinfo `0x37a720` (si) : playengine::AbstractInputDevice
## playengine::ExtIn

- vtable `0x37a6f0` offset 0: `0x6a4f0`
- virtual functions: `0x6a4f0`(slot 0)

## playengine::InputChannel

- typeinfo `0x37a640` (class)
## playengine::InputChannel

- vtable `0x37a610` offset 0: `0x6a230` `0x6a290`
- virtual functions: `0x6a230`(slot 0) `0x6a290`(slot 1)

## playengine::JogPulseReceiver

- typeinfo `0x37a8bc` (class)
## playengine::JogPulseReceiver


## playengine::Loop

- typeinfo `0x37f7ec` (si) : playengine::LoopCallback
## playengine::Loop


## playengine::LoopAdjust

- typeinfo `0x37f83c` (si) : playengine::JogPulseReceiver
## playengine::LoopAdjust


## playengine::LoopCallback

- typeinfo `0x37a8b4` (class)
## playengine::LoopCallback


## playengine::LoopQuantize

- typeinfo `0x37fb10` (vmi) : playengine::Loop, playengine::QuantizeCallback
## playengine::LoopQuantize

- vtable `0x37f870` offset 0: `0x8f0e8` `0x8f118` `0x87510` `0x89ef0` `0x8a490` `0x8c224` `0x8bf08` `0x8da50` `0x8eb70` `0x8a028`
- vtable `0x37f8c8` offset -48: `0x8f0e0` `0x8f110` `0x89ff4` `0x8a0b4`
- virtual functions: `0x87510`(slot 2) `0x89ef0`(slot 3) `0x89ff4`(slot 2) `0x8a028`(slot 9) `0x8a0b4`(slot 3) `0x8a490`(slot 4) `0x8bf08`(slot 6) `0x8c224`(slot 5) `0x8da50`(slot 7) `0x8eb70`(slot 8) `0x8f0e0`(slot 0) `0x8f0e8`(slot 0) `0x8f110`(slot 1) `0x8f118`(slot 1)

## playengine::Microphone

- typeinfo `0x37a764` (si) : playengine::AbstractInputDevice
## playengine::Microphone

- vtable `0x37a730` offset 0: `0x6a8fc` `0x6a81c` `0x6a7c4` `0x6a688`
- virtual functions: `0x6a688`(slot 3) `0x6a7c4`(slot 2) `0x6a81c`(slot 1) `0x6a8fc`(slot 0)

## playengine::Player

- typeinfo `0x37ab68` (vmi) : playengine::AbstractInputDevice, juce::Thread, common::ReaderCallback, common::CommonMessageQueue
## playengine::Player

- vtable `0x37a9e8` offset 0: `0x6e520` `0x6e918` `0x75eb0`
- vtable `0x37aa48` offset -88: `0x6e508` `0x6e900`
- virtual functions: `0x6e508`(slot 0) `0x6e520`(slot 0) `0x6e900`(slot 1) `0x6e918`(slot 1) `0x75eb0`(slot 2)

## playengine::QuantizeCallback

- typeinfo `0x37a8ac` (class)
## playengine::QuantizeCallback


## playengine::QuantizedBpm

- typeinfo `0x374b58` (si) : juce::Timer
## playengine::QuantizedBpm

- vtable `0x374b40` offset 0: `0x473e8` `0x47474` `0x4743c`
- virtual functions: `0x473e8`(slot 0) `0x4743c`(slot 2) `0x47474`(slot 1)

## playengine::ReverseQuantize

- typeinfo `0x37af28` (si) : playengine::QuantizeCallback
## playengine::ReverseQuantize

- vtable `0x37aef0` offset 0: `0x795c0`
- virtual functions: `0x795c0`(slot 0)

## playengine::SlipMoveACB

- typeinfo `0x37a894` (si) : playengine::AttCallback
## playengine::SlipMoveACB


## playengine::Sync

- typeinfo `0x374f14` (class)
## playengine::Sync


## playengine::SyncMaster

- typeinfo `0x375278` (class)
## playengine::SyncMaster

- vtable `0x375268` offset 0: `0x4f888` `0x4f8d4`
- virtual functions: `0x4f888`(slot 0) `0x4f8d4`(slot 1)

## playengine::UsbAudio

- typeinfo `0x37b120` (si) : playengine::AbstractInputDevice
## playengine::UsbAudio

- vtable `0x37b0f0` offset 0: `0x7d150`
- virtual functions: `0x7d150`(slot 0)

## rbpApplication

- typeinfo `0x35c7a8` (si) : juce::Thread
## rbpApplication

- vtable `0x35c790` offset 0: `0x2b778`
- virtual functions: `0x2b778`(slot 0)

## test::BpmTest

- typeinfo `0x426138` (si) : juce::Timer
## test::BpmTest

- vtable `0x426110` offset 0: `0x2660ec`
- virtual functions: `0x2660ec`(slot 0)

## ui::BrowseUiIfDpl

- typeinfo `0x426490` (vmi) : uif::IKeyHandler, uif::ILedStatServer, uif::UiTimer, ui::IWifiObserver
## ui::BrowseUiIfDpl

- vtable `0x4263e0` offset 0: `0x26ad38` `0x26adf0`
- vtable `0x426438` offset -96: `0x26ad20` `0x26add8`
- virtual functions: `0x26ad20`(slot 0) `0x26ad38`(slot 0) `0x26add8`(slot 1) `0x26adf0`(slot 1)

## ui::BugAutomatonIllumi

- typeinfo `0x42ae44` (si) : uif::Illuminator
## ui::BugAutomatonIllumi

- vtable `0x42ad20` offset 0: `0x2a01d8` `0x2a03c0`
- vtable `0x42ad7c` offset -140: `0x2a01c0` `0x2a03a8` `0x2a3e7c`
- virtual functions: `0x2a01c0`(slot 0) `0x2a01d8`(slot 0) `0x2a03a8`(slot 1) `0x2a03c0`(slot 1)

## ui::Caution

- typeinfo `0x4262c0` (si) : ui::ICaution
## ui::Caution


## ui::CautionManager

- typeinfo `0x4263c0` (vmi) : uif::IKeyHandler, uif::ILedStatServer
## ui::CautionManager

- vtable `0x426370` offset 0: `0x26aa88` `0x26abc4`
- vtable `0x426390` offset -56: `0x26aa80` `0x26abbc` `0x269408` `0x26aa74`
- virtual functions: `0x269408`(slot 2) `0x26aa74`(slot 3) `0x26aa80`(slot 0) `0x26aa88`(slot 0) `0x26abbc`(slot 1) `0x26abc4`(slot 1)

## ui::CautionManager::CautionStat

- typeinfo `0x423708` (vmi) : uif::UiObject, uif::UiTimer
## ui::CautionManager::CautionStat

- vtable `0x4236c8` offset 0: `0x248a68` `0x248acc` `0x248ba0`
- vtable `0x4236dc` offset -48: `0x248a60` `0x248ac4` `0x248b98`
- virtual functions: `0x248a60`(slot 0) `0x248a68`(slot 0) `0x248ac4`(slot 1) `0x248acc`(slot 1) `0x248b98`(slot 2) `0x248ba0`(slot 2)

## ui::CautionOnBrowse

- typeinfo `0x41dfe4` (si) : ui::Caution
## ui::CautionOnBrowse


## ui::CautionOnInfo

- typeinfo `0x41e008` (si) : ui::Caution
## ui::CautionOnInfo


## ui::CautionOnTop

- typeinfo `0x41dfd8` (si) : ui::Caution
## ui::CautionOnTop


## ui::CellAutomatonIllumi

- typeinfo `0x42ae1c` (si) : uif::Illuminator
## ui::CellAutomatonIllumi

- vtable `0x42ad90` offset 0: `0x2a022c` `0x2a0364`
- vtable `0x42adec` offset -140: `0x2a0214` `0x2a034c` `0x2a3e7c`
- virtual functions: `0x2a0214`(slot 0) `0x2a022c`(slot 0) `0x2a034c`(slot 1) `0x2a0364`(slot 1)

## ui::CertCallback

- typeinfo `0x420e68` (class)
## ui::CertCallback


## ui::CertThread

- typeinfo `0x427504` (vmi) : juce::Thread, common::CommonMessageQueue
## ui::CertThread

- vtable `0x4274c8` offset 0: `0x286b88` `0x286bcc` `0x286830`
- vtable `0x4274dc` offset -60: `0x286b80` `0x286bc4`
- virtual functions: `0x286830`(slot 2) `0x286b80`(slot 0) `0x286b88`(slot 0) `0x286bc4`(slot 1) `0x286bcc`(slot 1)

## ui::CheckerPattern

- typeinfo `0x427f38` (si) : ui::Panel
## ui::CheckerPattern

- vtable `0x427f10` offset 0: `0x2913b8` `0x2916b4`
- virtual functions: `0x2913b8`(slot 0) `0x2916b4`(slot 1)

## ui::ColorBarPattern

- typeinfo `0x427fa8` (si) : ui::Panel
## ui::ColorBarPattern

- vtable `0x427f80` offset 0: `0x2916c8` `0x29189c`
- virtual functions: `0x2916c8`(slot 0)

## ui::DBListViewData

- typeinfo `0x426020` (si) : ui::IListViewData
## ui::DBListViewData

- vtable `0x425fd8` offset 0: `0x265bb0`
- virtual functions: `0x265bb0`(slot 0)

## ui::DHCPClientWizard

- typeinfo `0x429de0` (si) : ui::Wizard
## ui::DHCPClientWizard

- vtable `0x429d78` offset 0: `0x260da0` `0x260f08`
- vtable `0x429db4` offset -76: `0x260d98` `0x260f00` `0x25f6a8`
- virtual functions: `0x260d98`(slot 0) `0x260da0`(slot 0) `0x260f00`(slot 1) `0x260f08`(slot 1)

## ui::DHCPClientWizard::DHCPSelect

- typeinfo `0x429c00` (si) : ui::Wizard::ListPage
## ui::DHCPClientWizard::DHCPSelect

- vtable `0x429980` offset 0: `0x297f14` `0x297cf8`
- vtable `0x4299c4` offset -20: `0x297f0c` `0x297cf0`
- virtual functions: `0x297cf0`(slot 1) `0x297cf8`(slot 1) `0x297f0c`(slot 0) `0x297f14`(slot 0)

## ui::DbProxy::BulkScroller

- typeinfo `0x426558` (vmi) : uif::UiObject, uif::UiTimer
## ui::DbProxy::BulkScroller

- vtable `0x426530` offset 0: `0x26fd18` `0x26fd7c` `0x26fde8`
- vtable `0x426544` offset -48: `0x26fd10` `0x26fd74` `0x26fde0`
- virtual functions: `0x26fd10`(slot 0) `0x26fd18`(slot 0) `0x26fd74`(slot 1) `0x26fd7c`(slot 1) `0x26fde0`(slot 2) `0x26fde8`(slot 2)

## ui::ErrorOnInfo

- typeinfo `0x41dff0` (si) : ui::Caution
## ui::ErrorOnInfo


## ui::ExRegistrarWizard

- typeinfo `0x42a394` (si) : ui::ShowPincodeWizard
## ui::ExRegistrarWizard

- vtable `0x42a2a8` offset 0: `0x29c12c` `0x29c1fc`
- vtable `0x42a2e4` offset -76: `0x29c124` `0x29c1f4` `0x25f6a8`
- virtual functions: `0x29c124`(slot 0) `0x29c12c`(slot 0) `0x29c1f4`(slot 1) `0x29c1fc`(slot 1)

## ui::FlashWriter

- typeinfo `0x429e64` (vmi) : uif::UiObject, juce::Thread, uif::IStandbyReqReciever
## ui::FlashWriter

- vtable `0x429e10` offset 0: `0x298510` `0x298598` `0x298170` `0x298154`
- vtable `0x429e3c` offset -108: `0x298500` `0x298588` `0x29814c`
- virtual functions: `0x29814c`(slot 2) `0x298154`(slot 3) `0x298170`(slot 2) `0x298500`(slot 0) `0x298510`(slot 0) `0x298588`(slot 1) `0x298598`(slot 1)

## ui::HidTransfer

- typeinfo `0x42b564` (si) : uif::UiTimer
## ui::HidTransfer

- vtable `0x42b538` offset 0: `0x2aa09c`
- virtual functions: `0x2aa09c`(slot 0)

## ui::HistoryRegisterer

- typeinfo `0x427bfc` (vmi) : uif::UiObject, uif::UiTimer
## ui::HistoryRegisterer

- vtable `0x427bb8` offset 0: `0x2305dc` `0x230640` `0x28f69c`
- vtable `0x427bcc` offset -48: `0x2305d4` `0x230638` `0x28f694`
- virtual functions: `0x2305d4`(slot 0) `0x2305dc`(slot 0) `0x230638`(slot 1) `0x230640`(slot 1) `0x28f694`(slot 2) `0x28f69c`(slot 2)

## ui::ICaution

- typeinfo `0x41e014` (class)
## ui::ICaution

- vtable `0x41dfc0` offset 0: `0x206610`
- virtual functions: `0x206610`(slot 0)

## ui::IInfoBrowser

- typeinfo `0x426a5c` (class)
## ui::IInfoBrowser

- vtable `0x426a38` offset 0: `0x273f68`
- virtual functions: `0x273f68`(slot 0)

## ui::IInfoViewData

- typeinfo `0x426a50` (si) : uif::IDataSet
## ui::IInfoViewData


## ui::IListViewData

- typeinfo `0x423ed4` (si) : uif::IDataSet
## ui::IListViewData

- vtable `0x423e38` offset 0: `0x24c7d4`
- virtual functions: `0x24c7d4`(slot 0)

## ui::IMIDIViewData

- typeinfo `0x4207e8` (si) : uif::IDataSet
## ui::IMIDIViewData


## ui::IMixStatServer

- typeinfo `0x4201a0` (class)
## ui::IMixStatServer


## ui::IPanelComPeer

- typeinfo `0x4270bc` (class)
## ui::IPanelComPeer

- vtable `0x427080` offset 0: `0x2823e4`
- virtual functions: `0x2823e4`(slot 0)

## ui::IPanelComReciever

- typeinfo `0x427250` (class)
## ui::IPanelComReciever


## ui::IPlayingStatServer

- typeinfo `0x421508` (class)
## ui::IPlayingStatServer


## ui::IReceptionForDB

- typeinfo `0x41f220` (si) : db::DbCallBack
## ui::IReceptionForDB


## ui::IReceptionForNETWORK

- typeinfo `0x41e57c` (class)
## ui::IReceptionForNETWORK


## ui::ITestModeViewData

- typeinfo `0x422b48` (si) : uif::IDataSet
## ui::ITestModeViewData


## ui::ITrkInfoManager

- typeinfo `0x422230` (class)
## ui::ITrkInfoManager


## ui::IWifiObserver

- typeinfo `0x421518` (class)
## ui::IWifiObserver

- vtable `0x421038` offset 0: `0x22f7c8`
- virtual functions: `0x22f7c8`(slot 0)

## ui::IWifiProxy

- typeinfo `0x41e560` (class)
## ui::IWifiProxy


## ui::InfoBrowser

- typeinfo `0x426b4c` (vmi) : uif::IViewer, ui::IInfoViewData, ui::IInfoBrowser
## ui::InfoBrowser

- vtable `0x426a98` offset 0: `0x274190` `0x2740e0`
- vtable `0x426b20` offset -68: `0x27409c`
- virtual functions: `0x27409c`(slot 0) `0x2740e0`(slot 1) `0x274190`(slot 0)

## ui::IpSettingWizard

- typeinfo `0x429f68` (si) : ui::Wizard
## ui::IpSettingWizard

- vtable `0x429eb0` offset 0: `0x261078` `0x26194c`
- vtable `0x429eec` offset -76: `0x261070` `0x261944` `0x25f6a8`
- virtual functions: `0x261070`(slot 0) `0x261078`(slot 0) `0x261944`(slot 1) `0x26194c`(slot 1)

## ui::JogSpeedGuesser

- typeinfo `0x42b4d0` (vmi) : uif::UiObject, uif::UiTimer
## ui::JogSpeedGuesser

- vtable `0x42b490` offset 0: `0x2a6a74` `0x2a69b4` `0x2a6d84`
- vtable `0x42b4a4` offset -48: `0x2a6a6c` `0x2a69ac` `0x2a6d7c`
- virtual functions: `0x2a69ac`(slot 1) `0x2a69b4`(slot 1) `0x2a6a6c`(slot 0) `0x2a6a74`(slot 0) `0x2a6d7c`(slot 2) `0x2a6d84`(slot 2)

## ui::JogTestMode

- typeinfo `0x422a98` (si) : uif::ISpecialMode::ISubMode
## ui::JogTestMode

- vtable `0x422a28` offset 0: `0x23dbe4` `0x243ec0`
- vtable `0x422a54` offset -56: `0x23dbdc` `0x243eb8` `0x23ec34` `0x23cd8c`
- virtual functions: `0x23cd8c`(slot 3) `0x23dbdc`(slot 0) `0x23dbe4`(slot 0) `0x23ec34`(slot 2) `0x243eb8`(slot 1) `0x243ec0`(slot 1)

## ui::JogTestMode::JogTestResult

- typeinfo `0x422ba4` (class)
## ui::JogTestMode::JogTestResult


## ui::JogTestMode::JogTestThread

- typeinfo `0x422bac` (si) : juce::Thread
## ui::JogTestMode::JogTestThread

- vtable `0x422a80` offset 0: `0x23d340` `0x23e328` `0x23def8`
- virtual functions: `0x23d340`(slot 0) `0x23def8`(slot 2) `0x23e328`(slot 1)

## ui::KeyInput

- typeinfo `0x42b1e0` (si) : uif::IKeyInput
## ui::KeyInput


## ui::KeyManager

- typeinfo `0x426d4c` (vmi) : uif::IKeyManager, common::GpioCallback
## ui::KeyManager

- vtable `0x426cc8` offset 0: `0x275a10` `0x275d5c` `0x2a47c0` `0x274250` `0x2a49c8` `0x2a4b4c` `0x2a4928` `0x2a4e84` `0x27462c` `0x274418`
- vtable `0x426d20` offset -148: `0x2759f8` `0x275d44` `0x274410`
- virtual functions: `0x274250`(slot 3) `0x274410`(slot 2) `0x274418`(slot 9) `0x27462c`(slot 8) `0x2759f8`(slot 0) `0x275a10`(slot 0) `0x275d44`(slot 1) `0x275d5c`(slot 1)

## ui::KeyTestMode

- typeinfo `0x422ad0` (si) : uif::ISpecialMode::ISubMode
## ui::KeyTestMode


## ui::LcdPatternTestMode

- typeinfo `0x422ac4` (si) : uif::ISpecialMode::ISubMode
## ui::LcdPatternTestMode


## ui::LedLcdTestMode

- typeinfo `0x422b84` (vmi) : uif::ISpecialMode::ISubMode, juce::Timer
## ui::LedLcdTestMode

- vtable `0x4229c8` offset 0: `0x23cee0` `0x23dd38`
- vtable `0x422a10` offset -64: `0x23ced0` `0x23dd28` `0x23d294`
- virtual functions: `0x23ced0`(slot 0) `0x23cee0`(slot 0) `0x23d294`(slot 2) `0x23dd28`(slot 1) `0x23dd38`(slot 1)

## ui::MasterInnards

- typeinfo `0x426eb0` (si) : uif::IMasterInnards
## ui::MasterInnards


## ui::MessageOnInfo

- typeinfo `0x41dffc` (si) : ui::Caution
## ui::MessageOnInfo


## ui::MicInnards

- typeinfo `0x426f5c` (si) : uif::IMicInnards
## ui::MicInnards

- vtable `0x426f20` offset 0: `0x27e914`
- virtual functions: `0x27e914`(slot 0)

## ui::MidiTransfer

- typeinfo `0x42b790` (class)
## ui::MidiTransfer

- vtable `0x42b780` offset 0: `0x2acbc4`
- virtual functions: `0x2acbc4`(slot 0)

## ui::Mixer

- typeinfo `0x4203fc` (vmi) : uif::MixerSkeleton, ui::IMixStatServer, uif::IAutoStandbyPermitter
## ui::Mixer

- vtable `0x420278` offset 0: `0x214e28` `0x21518c`
- vtable `0x420344` offset -100: `0x214e10` `0x215174` `0x214ad8`
- virtual functions: `0x214ad8`(slot 2) `0x214e10`(slot 0) `0x214e28`(slot 0) `0x215174`(slot 1) `0x21518c`(slot 1)

## ui::Mixer::InnarTimer

- typeinfo `0x4201cc` (si) : uif::UiTimer
## ui::Mixer::InnarTimer

- vtable `0x420130` offset 0: `0x216ecc`
- virtual functions: `0x216ecc`(slot 0)

## ui::Mixer::RecResultHandler

- typeinfo `0x4201c0` (si) : uif::IMsgHandler
## ui::Mixer::RecResultHandler

- vtable `0x420118` offset 0: `0x2172a4`
- virtual functions: `0x2172a4`(slot 0)

## ui::Mixer::RecResultHandler::DataSet

- typeinfo `0x420148` (si) : uif::IDataSet
## ui::Mixer::RecResultHandler::DataSet


## ui::MixerChInnards

- typeinfo `0x420548` (si) : uif::IMixerChInnards
## ui::MixerChInnards


## ui::MonoBarPattern

- typeinfo `0x427fe0` (si) : ui::Panel
## ui::MonoBarPattern

- vtable `0x427fb8` offset 0: `0x2918a0` `0x29189c`
- virtual functions: `0x2918a0`(slot 0)

## ui::NetworkSettingWizard

- typeinfo `0x42a11c` (si) : ui::Wizard
## ui::NetworkSettingWizard

- vtable `0x42a0b0` offset 0: `0x2606d8` `0x260874`
- vtable `0x42a0ec` offset -76: `0x2606d0` `0x26086c` `0x25f6a8`
- virtual functions: `0x2606d0`(slot 0) `0x2606d8`(slot 0) `0x26086c`(slot 1) `0x260874`(slot 1)

## ui::NetworkSettingWizard::SecuritySelect

- typeinfo `0x42a070` (si) : ui::Wizard::ListPage
## ui::NetworkSettingWizard::SecuritySelect

- vtable `0x429fd0` offset 0: `0x29aad8` `0x29abfc`
- vtable `0x42a014` offset -20: `0x29aad0` `0x29abf4`
- virtual functions: `0x29aad0`(slot 0) `0x29aad8`(slot 0) `0x29abf4`(slot 1) `0x29abfc`(slot 1)

## ui::Panel

- typeinfo `0x4284e4` (si) : ui::UiComponent
## ui::Panel

- vtable `0x4284c8` offset 0: `0x292200` `0x29189c`
- virtual functions: `0x29189c`(slot 1) `0x292200`(slot 0)

## ui::PanelComController

- typeinfo `0x42073c` (vmi) : uif::UiTimer, uif::UiObject
## ui::PanelComController

- vtable `0x4206f8` offset 0: `0x21ab40` `0x21ab94` `0x21a350`
- vtable `0x42070c` offset -32: `0x21ab38` `0x21ab8c`
- virtual functions: `0x21a350`(slot 2) `0x21ab38`(slot 0) `0x21ab40`(slot 0) `0x21ab8c`(slot 1) `0x21ab94`(slot 1)

## ui::PanelComPeer

- typeinfo `0x4236f0` (si) : ui::PanelComPeerLinux
## ui::PanelComPeer

- vtable `0x423650` offset 0: `0x2489e8` `0x248a28` `0x281650` `0x28152c`
- vtable `0x423694` offset -64: `0x2489d8` `0x248a18` `0x28154c` `0x281500` `0x2815e4` `0x2814d0`
- virtual functions: `0x2489d8`(slot 0) `0x2489e8`(slot 0) `0x248a18`(slot 1) `0x248a28`(slot 1)

## ui::PanelComPeerLinux

- typeinfo `0x42719c` (vmi) : ui::IPanelComPeer, juce::Thread, uif::MsgManager
## ui::PanelComPeerLinux

- vtable `0x427118` offset 0: `0x282010` `0x2821f8` `0x281650` `0x28152c`
- vtable `0x42715c` offset -64: `0x282000` `0x2821e8` `0x28154c` `0x281500` `0x2815e4` `0x2814d0`
- virtual functions: `0x2814d0`(slot 5) `0x281500`(slot 3) `0x28152c`(slot 3) `0x28154c`(slot 2) `0x2815e4`(slot 4) `0x281650`(slot 2) `0x282000`(slot 0) `0x282010`(slot 0) `0x2821e8`(slot 1) `0x2821f8`(slot 1)

## ui::PanelComPeerLinux::MemorandomTimer

- typeinfo `0x4270c4` (si) : uif::UiTimer
## ui::PanelComPeerLinux::MemorandomTimer

- vtable `0x4270a0` offset 0: `0x282414`
- virtual functions: `0x282414`(slot 0)

## ui::PanelComReciever

- typeinfo `0x427308` (vmi) : uif::UiObject, ui::IPanelComReciever
## ui::PanelComReciever

- vtable `0x4272c8` offset 0: `0x285b6c` `0x285df0` `0x285160`
- vtable `0x4272dc` offset -48: `0x285b64` `0x285de8` `0x285158`
- virtual functions: `0x285158`(slot 2) `0x285160`(slot 2) `0x285b64`(slot 0) `0x285b6c`(slot 0) `0x285de8`(slot 1) `0x285df0`(slot 1)

## ui::PcChController

- typeinfo `0x420970` (vmi) : uif::IViewer, uif::ILedStatServer, ui::IMIDIViewData
## ui::PcChController

- vtable `0x420890` offset 0: `0x2209e8` `0x220ae0`
- vtable `0x4208dc` offset -72: `0x2209d8` `0x220ad0` `0x20d8c8`
- virtual functions: `0x20d8c8`(slot 2) `0x2209d8`(slot 0) `0x2209e8`(slot 0) `0x220ad0`(slot 1) `0x220ae0`(slot 1)

## ui::PcChController::LoadTimer

- typeinfo `0x420948` (si) : uif::UiTimer
## ui::PcChController::LoadTimer

- vtable `0x420810` offset 0: `0x220968`
- virtual functions: `0x220968`(slot 0)

## ui::PcControlBfxRotaryData

- typeinfo `0x427598` (si) : ui::PcControlKeyData
## ui::PcControlBfxRotaryData

- vtable `0x427548` offset 0: `0x28e220`
- virtual functions: `0x28e220`(slot 0)

## ui::PcControlCert::ActivateWatchTimer

- typeinfo `0x4274bc` (si) : uif::UiTimer
## ui::PcControlCert::ActivateWatchTimer


## ui::PcControlDeckSelectData

- typeinfo `0x4275b0` (si) : ui::PcControlKeyData
## ui::PcControlDeckSelectData


## ui::PcControlJogData

- typeinfo `0x42b948` (si) : ui::PcControlKeyData
## ui::PcControlJogData


## ui::PcControlKeyData

- typeinfo `0x42b8f8` (class)
## ui::PcControlKeyData


## ui::PcControlKeyServer

- typeinfo `0x427590` (class)
## ui::PcControlKeyServer

- vtable `0x427538` offset 0: `0x28e420` `0x28eb6c`
- virtual functions: `0x28e420`(slot 0) `0x28eb6c`(slot 1)

## ui::PcControlLedData

- typeinfo `0x427738` (class)
## ui::PcControlLedData


## ui::PcControlLongPressData

- typeinfo `0x42b978` (si) : ui::PcControlKeyData
## ui::PcControlLongPressData


## ui::PcControlMacAddress

- typeinfo `0x420c1c` (vmi) : common::HidInputCallback
## ui::PcControlMacAddress


## ui::PcControlPadData

- typeinfo `0x4275a4` (si) : ui::PcControlKeyData
## ui::PcControlPadData


## ui::PcControlTempoSliderData

- typeinfo `0x42b920` (si) : ui::PcControlKeyData
## ui::PcControlTempoSliderData


## ui::PcControlViewServer

- typeinfo `0x420fa4` (vmi) : juce::MidiInputCallback, common::HidInputCallback, ui::CertCallback
## ui::PcControlViewServer

- vtable `0x420f40` offset 0: `0x226d40` `0x227408` `0x22677c`
- vtable `0x420f74` offset -8: `0x226d30` `0x2273f8` `0x2240e0`
- virtual functions: `0x2240e0`(slot 2) `0x22677c`(slot 2) `0x226d30`(slot 0) `0x226d40`(slot 0) `0x2273f8`(slot 1) `0x227408`(slot 1)

## ui::PcController

- typeinfo `0x420b54` (vmi) : uif::IKeyHandler, uif::ILedStatServer, ui::UsbMountCallback, uif::IAutoStandbyPermitter
## ui::PcController

- vtable `0x420ad8` offset 0: `0x222668` `0x22281c`
- vtable `0x420b2c` offset -68: `0x222650` `0x222804` `0x2225a4`
- virtual functions: `0x2225a4`(slot 2) `0x222650`(slot 0) `0x222668`(slot 0) `0x222804`(slot 1) `0x22281c`(slot 1)

## ui::PcController::ConnectionHandler

- typeinfo `0x420a2c` (si) : uif::IMsgHandler
## ui::PcController::ConnectionHandler

- vtable `0x4209c0` offset 0: `0x22274c`
- virtual functions: `0x22274c`(slot 0)

## ui::PcController::PcCntlMsgHandler

- typeinfo `0x420a20` (si) : uif::IMsgHandler
## ui::PcController::PcCntlMsgHandler

- vtable `0x4209a8` offset 0: `0x222908`
- virtual functions: `0x222908`(slot 0)

## ui::PcController::PcCntlMsgHandler::DataSet

- typeinfo `0x420a38` (si) : uif::IDataSet
## ui::PcController::PcCntlMsgHandler::DataSet


## ui::PincodeWizard

- typeinfo `0x42a1a8` (si) : ui::Wizard
## ui::PincodeWizard

- vtable `0x42a140` offset 0: `0x260330` `0x260430`
- vtable `0x42a17c` offset -76: `0x260328` `0x260428` `0x25f6a8`
- virtual functions: `0x260328`(slot 0) `0x260330`(slot 0) `0x260428`(slot 1) `0x260430`(slot 1)

## ui::Player

- typeinfo `0x421c98` (vmi) : uif::PlayerSkeleton, ui::IPlayingStatServer, uif::UiTimer, uif::IAutoStandbyPermitter, uif::IScreenSaverPermitter, ui::IWifiObserver
## ui::Player

- vtable `0x421af8` offset 0: `0x22e054` `0x22e920`
- vtable `0x421c18` offset -168: `0x22e024` `0x22e8f0` `0x227a44`
- virtual functions: `0x227a44`(slot 2) `0x22e024`(slot 0) `0x22e054`(slot 0) `0x22e8f0`(slot 1) `0x22e920`(slot 1)

## ui::Player::ChangeSyncMasterResultHandler

- typeinfo `0x4215c4` (si) : uif::IMsgHandler
## ui::Player::ChangeSyncMasterResultHandler


## ui::Player::CueBufferedResultHandler

- typeinfo `0x421588` (si) : uif::IMsgHandler
## ui::Player::CueBufferedResultHandler


## ui::Player::CueBufferedResultHandler::DataSet

- typeinfo `0x421294` (si) : uif::IDataSet
## ui::Player::CueBufferedResultHandler::DataSet


## ui::Player::CueResultHandler

- typeinfo `0x42157c` (si) : uif::IMsgHandler
## ui::Player::CueResultHandler

- vtable `0x421138` offset 0: `0x2303c4`
- virtual functions: `0x2303c4`(slot 0)

## ui::Player::CueResultHandler::DataSet

- typeinfo `0x4212a0` (si) : uif::IDataSet
## ui::Player::CueResultHandler::DataSet


## ui::Player::CueSetResultHandler

- typeinfo `0x42154c` (si) : uif::IMsgHandler
## ui::Player::CueSetResultHandler

- vtable `0x4210d8` offset 0: `0x230524`
- virtual functions: `0x230524`(slot 0)

## ui::Player::CueUpdateHandler

- typeinfo `0x421564` (si) : uif::IMsgHandler
## ui::Player::CueUpdateHandler

- vtable `0x421108` offset 0: `0x230b44`
- virtual functions: `0x230b44`(slot 0)

## ui::Player::CueUpdateHandler::DataSet

- typeinfo `0x421304` (si) : uif::IDataSet
## ui::Player::CueUpdateHandler::DataSet


## ui::Player::EmergencyHandler

- typeinfo `0x421558` (si) : uif::IMsgHandler
## ui::Player::EmergencyHandler


## ui::Player::EmergencyResultHandler

- typeinfo `0x4215d0` (si) : uif::IMsgHandler
## ui::Player::EmergencyResultHandler


## ui::Player::EmergencyResultHandler::DataSet

- typeinfo `0x421270` (si) : uif::IDataSet
## ui::Player::EmergencyResultHandler::DataSet


## ui::Player::GridOffsetHandler

- typeinfo `0x4215ac` (si) : uif::IMsgHandler
## ui::Player::GridOffsetHandler

- vtable `0x421198` offset 0: `0x2306a4`
- virtual functions: `0x2306a4`(slot 0)

## ui::Player::GridOffsetHandler::DataSet

- typeinfo `0x42127c` (si) : uif::IDataSet
## ui::Player::GridOffsetHandler::DataSet


## ui::Player::HotCueAutoLoadedResultHandler

- typeinfo `0x421594` (si) : uif::IMsgHandler
## ui::Player::HotCueAutoLoadedResultHandler

- vtable `0x421168` offset 0: `0x230d34`
- virtual functions: `0x230d34`(slot 0)

## ui::Player::HotCueAutoLoadedResultHandler::DataSet

- typeinfo `0x421288` (si) : uif::IDataSet
## ui::Player::HotCueAutoLoadedResultHandler::DataSet


## ui::Player::HotCueLed

- typeinfo `0x4215f4` (si) : uif::UiTimer
## ui::Player::HotCueLed


## ui::Player::HotCueLoadingStartHandler

- typeinfo `0x4215a0` (si) : uif::IMsgHandler
## ui::Player::HotCueLoadingStartHandler


## ui::Player::LedTimer

- typeinfo `0x421600` (si) : uif::UiTimer
## ui::Player::LedTimer


## ui::Player::LoadNextResultHandler

- typeinfo `0x4215b8` (si) : uif::IMsgHandler
## ui::Player::LoadNextResultHandler


## ui::Player::LoadResultHandler

- typeinfo `0x421534` (si) : uif::IMsgHandler
## ui::Player::LoadResultHandler


## ui::Player::LoopAdjustTimer

- typeinfo `0x421c78` (si) : uif::UiTimer
## ui::Player::LoopAdjustTimer


## ui::Player::LoopLedTimer

- typeinfo `0x42160c` (si) : uif::UiTimer
## ui::Player::LoopLedTimer


## ui::Player::MemoryCueCallHandler

- typeinfo `0x4215e8` (si) : uif::IMsgHandler
## ui::Player::MemoryCueCallHandler

- vtable `0x421210` offset 0: `0x2301f8`
- virtual functions: `0x2301f8`(slot 0)

## ui::Player::MemoryCueHandler

- typeinfo `0x421570` (si) : uif::IMsgHandler
## ui::Player::MemoryCueHandler

- vtable `0x421120` offset 0: `0x230b9c`
- virtual functions: `0x230b9c`(slot 0)

## ui::Player::MemoryCueHandler::DataSet

- typeinfo `0x4212f8` (si) : uif::IDataSet
## ui::Player::MemoryCueHandler::DataSet


## ui::Player::TrackSearchHandler

- typeinfo `0x4215dc` (si) : uif::IMsgHandler
## ui::Player::TrackSearchHandler


## ui::Player::UnloadResultHandler

- typeinfo `0x421540` (si) : uif::IMsgHandler
## ui::Player::UnloadResultHandler

- vtable `0x4210c0` offset 0: `0x22f880`
- virtual functions: `0x22f880`(slot 0)

## ui::Player::UnloadResultHandler::DataSet

- typeinfo `0x421750` (si) : uif::IDataSet
## ui::Player::UnloadResultHandler::DataSet


## ui::PlayerInnards

- typeinfo `0x4220f0` (si) : uif::IPlayerInnards
## ui::PlayerInnards

- vtable `0x421ef8` offset 0: `0x236f60` `0x236fd4` `0x236784` `0x232200` `0x2321d4` `0x2321a8` `0x2320d4`
- virtual functions: `0x2320d4`(slot 6) `0x2321a8`(slot 5) `0x2321d4`(slot 4) `0x232200`(slot 3) `0x236784`(slot 2) `0x236f60`(slot 0) `0x236fd4`(slot 1)

## ui::PlayerInnards::LoopAdjSearchTimer

- typeinfo `0x4220cc` (si) : uif::UiTimer
## ui::PlayerInnards::LoopAdjSearchTimer

- vtable `0x421ee0` offset 0: `0x236ef0`
- virtual functions: `0x236ef0`(slot 0)

## ui::PowerManager

- typeinfo `0x427d44` (si) : uif::IPowerManager
## ui::PowerManager

- vtable `0x427cc0` offset 0: `0x28fe28` `0x28ffb4` `0x21050c` `0x2111a0` `0x290114` `0x211238` `0x211258`
- vtable `0x427d1c` offset -72: `0x28fe18` `0x28ffa4` `0x211750`
- virtual functions: `0x211238`(slot 5) `0x211258`(slot 6) `0x28fe18`(slot 0) `0x28fe28`(slot 0) `0x28ffa4`(slot 1) `0x28ffb4`(slot 1) `0x290114`(slot 4)

## ui::PowerManager::WaitTimer

- typeinfo `0x427c50` (vmi) : uif::UiTimer, uif::IStandbyReqReciever
## ui::PowerManager::WaitTimer

- vtable `0x427c20` offset 0: `0x290144` `0x29018c`
- vtable `0x427c38` offset -32: `0x29013c` `0x290184` `0x29012c`
- virtual functions: `0x29012c`(slot 2) `0x29013c`(slot 0) `0x290144`(slot 0) `0x290184`(slot 1) `0x29018c`(slot 1)

## ui::RbController

- typeinfo `0x427ed4` (vmi) : uif::IListViewer, uif::ILedStatServer, ui::IWifiObserver
## ui::RbController

- vtable `0x427db0` offset 0: `0x2912e8` `0x291200`
- vtable `0x427e2c` offset -104: `0x2912d8` `0x2911f0` `0x290dec`
- virtual functions: `0x290dec`(slot 2) `0x2911f0`(slot 1) `0x291200`(slot 1) `0x2912d8`(slot 0) `0x2912e8`(slot 0)

## ui::Reception

- typeinfo `0x41f418` (vmi) : ui::UiObjectManager, ui::IReceptionForDB, djengine::EngineCB
## ui::Reception

- vtable `0x41f290` offset 0: `0x20f490` `0x20f4fc` `0x244630` `0x20e5dc` `0x20e6a4` `0x20e59c` `0x20e55c` `0x20e4f4` `0x20dcc0` `0x20dcdc` `0x20dcec` `0x20dcfc` `0x20e460` `0x20e66c` `0x20dd0c` `0x20dd1c` `0x20e440` `0x20e630` `0x20e3e4` `0x20e388` `0x20e330` `0x20e2a4` `0x20e250` `0x20e1fc` `0x20e1a8` `0x20e154` `0x20e138` `0x20e0e0` `0x20dd2c` `0x20e068` `0x20dfd8` `0x20df78` `0x20dee8` `0x20dd84` `0x20de80` `0x20ddfc` `0x20ddd4` `0x20ddb4`
- vtable `0x41f3c0` offset -232: `0x20f470` `0x20f4dc` `0x20e130` `0x20e0d8` `0x20dd24` `0x20e060` `0x20dfd0` `0x20df70` `0x20dee0` `0x20dd7c` `0x20ddac`
- virtual functions: `0x20dcc0`(slot 8) `0x20dcdc`(slot 9) `0x20dcec`(slot 10) `0x20dcfc`(slot 11) `0x20dd0c`(slot 14) `0x20dd1c`(slot 15) `0x20dd24`(slot 4) `0x20dd2c`(slot 28) `0x20dd7c`(slot 9) `0x20dd84`(slot 33) `0x20ddac`(slot 10) `0x20ddb4`(slot 37) `0x20ddd4`(slot 36) `0x20ddfc`(slot 35) `0x20de80`(slot 34) `0x20dee0`(slot 8) `0x20dee8`(slot 32) `0x20df70`(slot 7) `0x20df78`(slot 31) `0x20dfd0`(slot 6) `0x20dfd8`(slot 30) `0x20e060`(slot 5) `0x20e068`(slot 29) `0x20e0d8`(slot 3) `0x20e0e0`(slot 27) `0x20e130`(slot 2) `0x20e138`(slot 26) `0x20e154`(slot 25) `0x20e1a8`(slot 24) `0x20e1fc`(slot 23) `0x20e250`(slot 22) `0x20e2a4`(slot 21) `0x20e330`(slot 20) `0x20e388`(slot 19) `0x20e3e4`(slot 18) `0x20e440`(slot 16) `0x20e460`(slot 12) `0x20e4f4`(slot 7) `0x20e55c`(slot 6) `0x20e59c`(slot 5) `0x20e5dc`(slot 3) `0x20e630`(slot 17) `0x20e66c`(slot 13) `0x20e6a4`(slot 4) `0x20f470`(slot 0) `0x20f490`(slot 0) `0x20f4dc`(slot 1) `0x20f4fc`(slot 1)

## ui::ScreenSaverManager

- typeinfo `0x427d6c` (si) : uif::IScreenSaverManager
## ui::ScreenSaverManager

- vtable `0x427c90` offset 0: `0x2901dc` `0x290250` `0x28f820` `0x20fb1c`
- vtable `0x427ca8` offset -48: `0x2901d4` `0x290248` `0x20fb14`
- virtual functions: `0x28f820`(slot 2) `0x2901d4`(slot 0) `0x2901dc`(slot 0) `0x290248`(slot 1) `0x290250`(slot 1)

## ui::SelectorTestMode

- typeinfo `0x422648` (si) : uif::ISpecialMode::ISubMode
## ui::SelectorTestMode


## ui::Settings

- typeinfo `0x424ad0` (vmi) : uif::UiObject, uif::UiTimer, uif::ISetting, uif::ILangSetting, uif::IPowerSetting, uif::IDisplaySetting, uif::IPlayerSetting, uif::IMixerSetting
## ui::Settings

- vtable `0x4248f0` offset 0: `0x257ac4` `0x258e88` `0x255d3c` `0x252168` `0x2579b4`
- vtable `0x424a50` offset -112: `0x257a8c` `0x258e50`
- virtual functions: `0x252168`(slot 3) `0x255d3c`(slot 2) `0x2579b4`(slot 4) `0x257a8c`(slot 0) `0x257ac4`(slot 0) `0x258e50`(slot 1) `0x258e88`(slot 1)

## ui::ShowPincodeWizard

- typeinfo `0x42a36c` (si) : ui::Wizard
## ui::ShowPincodeWizard

- vtable `0x42a258` offset 0: `0x260538` `0x260604`
- vtable `0x42a294` offset -76: `0x260530` `0x2605fc` `0x25f6a8`
- virtual functions: `0x260530`(slot 0) `0x260538`(slot 0) `0x2605fc`(slot 1) `0x260604`(slot 1)

## ui::ShowPincodeWizard::ShowPinPage

- typeinfo `0x42a328` (vmi) : uif::IWizard::IPage, uif::IViewer, ui::IWifiObserver
## ui::ShowPincodeWizard::ShowPinPage

- vtable `0x42a1b8` offset 0: `0x29c06c` `0x29bf9c`
- vtable `0x42a218` offset -84: `0x29c05c` `0x29bf8c`
- virtual functions: `0x29bf8c`(slot 1) `0x29bf9c`(slot 1) `0x29c05c`(slot 0) `0x29c06c`(slot 0)

## ui::SimpleIllumi

- typeinfo `0x42ae64` (si) : uif::Illuminator
## ui::SimpleIllumi

- vtable `0x42acb0` offset 0: `0x2a0184` `0x2a041c`
- vtable `0x42ad0c` offset -140: `0x2a016c` `0x2a0404` `0x2a3e7c`
- virtual functions: `0x2a016c`(slot 0) `0x2a0184`(slot 0) `0x2a0404`(slot 1) `0x2a041c`(slot 1)

## ui::SsidSelectWizard

- typeinfo `0x42a6c0` (vmi) : ui::Wizard, ui::IWifiObserver
## ui::SsidSelectWizard

- vtable `0x42a538` offset 0: `0x260a20` `0x260be0`
- vtable `0x42a58c` offset -80: `0x260a10` `0x260bd0`
- virtual functions: `0x260a10`(slot 0) `0x260a20`(slot 0) `0x260bd0`(slot 1) `0x260be0`(slot 1)

## ui::SsidSelectWizard::SecuritySelect

- typeinfo `0x42a4c0` (si) : ui::Wizard::ListPage
## ui::SsidSelectWizard::SecuritySelect

- vtable `0x42a408` offset 0: `0x29d584` `0x29d83c`
- vtable `0x42a44c` offset -20: `0x29d57c` `0x29d834`
- virtual functions: `0x29d57c`(slot 0) `0x29d584`(slot 0) `0x29d834`(slot 1) `0x29d83c`(slot 1)

## ui::SsidSelectWizard::SsidItem

- typeinfo `0x42a4b4` (si) : ui::Wizard::ListItem
## ui::SsidSelectWizard::SsidItem


## ui::SsidSelectWizard::SsidSelect

- typeinfo `0x42a69c` (si) : ui::Wizard::ListPage
## ui::SsidSelectWizard::SsidSelect

- vtable `0x42a5d0` offset 0: `0x29d6b0` `0x29d970`
- vtable `0x42a614` offset -20: `0x29d6a8` `0x29d968`
- virtual functions: `0x29d6a8`(slot 0) `0x29d6b0`(slot 0) `0x29d968`(slot 1) `0x29d970`(slot 1)

## ui::StaticInfomation

- typeinfo `0x41e1e8` (vmi) : juce::DeletedAtShutdown
## ui::StaticInfomation

- vtable `0x41e1d8` offset 0: `0x208eec`
- virtual functions: `0x208eec`(slot 0)

## ui::StaticListViewData

- typeinfo `0x423ee0` (si) : ui::IListViewData
## ui::StaticListViewData


## ui::StaticTestModeViewData

- typeinfo `0x422b54` (si) : ui::ITestModeViewData
## ui::StaticTestModeViewData


## ui::StripePattern

- typeinfo `0x428018` (si) : ui::Panel
## ui::StripePattern

- vtable `0x427ff0` offset 0: `0x291a64` `0x29189c`
- virtual functions: `0x291a64`(slot 0)

## ui::SubnetWizard

- typeinfo `0x429f8c` (si) : ui::Wizard
## ui::SubnetWizard

- vtable `0x429f00` offset 0: `0x261a54` `0x261b54`
- vtable `0x429f3c` offset -76: `0x261a4c` `0x261b4c` `0x25f6a8`
- virtual functions: `0x261a4c`(slot 0) `0x261a54`(slot 0) `0x261b4c`(slot 1) `0x261b54`(slot 1)

## ui::SwitchTestMode

- typeinfo `0x422b04` (vmi) : uif::ISpecialMode::ISubMode, common::GpioCallback
## ui::SwitchTestMode

- vtable `0x422558` offset 0: `0x23e86c` `0x23e978`
- vtable `0x4225a0` offset -64: `0x23e85c` `0x23e968` `0x23ce38`
- virtual functions: `0x23ce38`(slot 2) `0x23e85c`(slot 0) `0x23e86c`(slot 0) `0x23e968`(slot 1) `0x23e978`(slot 1)

## ui::TempoSlider

- typeinfo `0x427258` (class)
## ui::TempoSlider


## ui::TestMode

- typeinfo `0x422de8` (vmi) : uif::ISpecialMode, juce::Timer, uif::IAutoStandbyPermitter, uif::IScreenSaverPermitter
## ui::TestMode

- vtable `0x422d50` offset 0: `0x2440bc` `0x2442e4`
- vtable `0x422dc0` offset -108: `0x24409c` `0x2442c4` `0x23cdd0`
- virtual functions: `0x23cdd0`(slot 2) `0x24409c`(slot 0) `0x2440bc`(slot 0) `0x2442c4`(slot 1) `0x2442e4`(slot 1)

## ui::TestModeDisplay

- typeinfo `0x422398` (si) : juce::Thread
## ui::TestModeDisplay

- vtable `0x422368` offset 0: `0x23937c`
- virtual functions: `0x23937c`(slot 0)

## ui::Text

- typeinfo `0x428584` (si) : ui::UiComponent
## ui::Text

- vtable `0x428568` offset 0: `0x292674`
- virtual functions: `0x292674`(slot 0)

## ui::TotalMainIfUi

- typeinfo `0x426510` (vmi) : uif::IKeyHandler, uif::ILedStatServer
## ui::TotalMainIfUi


## ui::TrackInfo

- typeinfo `0x422248` (vmi) : uif::ITrackInfo, juce::ReferenceCountedObject
## ui::TrackInfo

- vtable `0x4221e8` offset 0: `0x239064` `0x2390d4`
- vtable `0x4221f8` offset -892: `0x23905c` `0x2390cc`
- virtual functions: `0x23905c`(slot 0) `0x239064`(slot 0) `0x2390cc`(slot 1) `0x2390d4`(slot 1)

## ui::TrkInfoDataSet

- typeinfo `0x4221b8` (si) : uif::IDataSet
## ui::TrkInfoDataSet

- vtable `0x422158` offset 0: `0x237d2c` `0x237e04` `0x237e80`
- virtual functions: `0x237d2c`(slot 0) `0x237e04`(slot 1) `0x237e80`(slot 2)

## ui::TrkInfoManager

- typeinfo `0x422308` (si) : ui::ITrkInfoManager
## ui::TrkInfoManager

- vtable `0x4222c8` offset 0: `0x239144` `0x23925c` `0x2383f4` `0x23867c`
- virtual functions: `0x2383f4`(slot 2) `0x23867c`(slot 3) `0x239144`(slot 0) `0x23925c`(slot 1)

## ui::UiComponent

- typeinfo `0x4284a8` (class)
## ui::UiComponent

- vtable `0x428498` offset 0: `0xecc4`

## ui::UiObjectManager

- typeinfo `0x4237d0` (vmi) : uif::UiObject, uif::ISpecialModeSwitcher, juce::DeletedAtShutdown
## ui::UiObjectManager

- vtable `0x423780` offset 0: `0x20e95c` `0x20f560` `0x244630`
- vtable `0x4237a8` offset -52: `0x20e94c` `0x20f550`
- virtual functions: `0x20e94c`(slot 0) `0x20e95c`(slot 0) `0x20f550`(slot 1) `0x20f560`(slot 1) `0x244630`(slot 2)

## ui::UsbBrowser

- typeinfo `0x423fac` (vmi) : uif::ILedStatServer, uif::IViewer
## ui::UsbBrowser

- vtable `0x423f50` offset 0: `0x24be74` `0x24bf48` `0x24bc9c`
- vtable `0x423f70` offset -8: `0x24be6c` `0x24bf40`
- virtual functions: `0x24bc9c`(slot 2) `0x24be6c`(slot 0) `0x24be74`(slot 0) `0x24bf40`(slot 1) `0x24bf48`(slot 1)

## ui::UsbBrowser::DispInfoHandler

- typeinfo `0x423ec8` (si) : uif::IMsgHandler
## ui::UsbBrowser::DispInfoHandler

- vtable `0x423e20` offset 0: `0x24c9d8`
- virtual functions: `0x24c9d8`(slot 0)

## ui::UsbCaution

- typeinfo `0x423ff4` (si) : uif::UiObject
## ui::UsbCaution

- vtable `0x423fd0` offset 0: `0x24ca5c`
- virtual functions: `0x24ca5c`(slot 0)

## ui::UsbCautionCallback

- typeinfo `0x4242f8` (class)
## ui::UsbCautionCallback


## ui::UsbCautionManager

- typeinfo `0x4285dc` (vmi) : juce::Thread, uif::UiTimer
## ui::UsbCautionManager

- vtable `0x428590` offset 0: `0x292c6c` `0x292d50` `0x292924` `0x292818`
- vtable `0x4285a8` offset -64: `0x292c64` `0x292d48` `0x292810`
- virtual functions: `0x292810`(slot 2) `0x292818`(slot 3) `0x292924`(slot 2) `0x292c64`(slot 0) `0x292c6c`(slot 0) `0x292d48`(slot 1) `0x292d50`(slot 1)

## ui::UsbMountCallback

- typeinfo `0x41e58c` (class)
## ui::UsbMountCallback


## ui::UsbMountManager

- typeinfo `0x424080` (si) : juce::Thread
## ui::UsbMountManager

- vtable `0x424050` offset 0: `0x24d284` `0x24d394` `0x24cb38`
- virtual functions: `0x24cb38`(slot 2) `0x24d284`(slot 0) `0x24d394`(slot 1)

## ui::UsbMountManager::PathDecider

- typeinfo `0x424018` (si) : juce::Timer
## ui::UsbMountManager::PathDecider

- vtable `0x424000` offset 0: `0x24d9a8`
- virtual functions: `0x24d9a8`(slot 0)

## ui::UsbRbmDBCntlMsgSet

- typeinfo `0x423df0` (si) : uif::IDataSet
## ui::UsbRbmDBCntlMsgSet


## ui::UsbRbmDevMsgSet

- typeinfo `0x423b10` (si) : uif::IDataSet
## ui::UsbRbmDevMsgSet


## ui::UsbRbmManager

- typeinfo `0x423d30` (vmi) : uif::UiObject, ui::UsbRbmMonitorCallback, uif::UiTimer
## ui::UsbRbmManager

- vtable `0x423cd8` offset 0: `0x249304` `0x249638` `0x249fcc` `0x24a630`
- vtable `0x423d04` offset -56: `0x2492f4` `0x249628` `0x24a628`
- virtual functions: `0x2492f4`(slot 0) `0x249304`(slot 0) `0x249628`(slot 1) `0x249638`(slot 1) `0x249fcc`(slot 2) `0x24a628`(slot 2) `0x24a630`(slot 3)

## ui::UsbRbmManager::HistoryChangeHandler

- typeinfo `0x423aec` (si) : uif::IMsgHandler
## ui::UsbRbmManager::HistoryChangeHandler

- vtable `0x423a18` offset 0: `0x24af34`
- virtual functions: `0x24af34`(slot 0)

## ui::UsbRbmManager::PlaylistChangeHandler

- typeinfo `0x423af8` (si) : uif::IMsgHandler
## ui::UsbRbmManager::PlaylistChangeHandler

- vtable `0x423a30` offset 0: `0x24af48`
- virtual functions: `0x24af48`(slot 0)

## ui::UsbRbmManager::RatingChangeHandler

- typeinfo `0x423b04` (si) : uif::IMsgHandler
## ui::UsbRbmManager::RatingChangeHandler

- vtable `0x423a48` offset 0: `0x24af5c`
- virtual functions: `0x24af5c`(slot 0)

## ui::UsbRbmManager::TaglistChangeHandler

- typeinfo `0x423ae0` (si) : uif::IMsgHandler
## ui::UsbRbmManager::TaglistChangeHandler

- vtable `0x423a00` offset 0: `0x24af20`
- virtual functions: `0x24af20`(slot 0)

## ui::UsbRbmManager::UsbRbmConnectHandler

- typeinfo `0x423ab0` (si) : uif::IMsgHandler
## ui::UsbRbmManager::UsbRbmConnectHandler

- vtable `0x4239a0` offset 0: `0x24aed0`
- virtual functions: `0x24aed0`(slot 0)

## ui::UsbRbmManager::UsbRbmDisconnectHandler

- typeinfo `0x423abc` (si) : uif::IMsgHandler
## ui::UsbRbmManager::UsbRbmDisconnectHandler

- vtable `0x4239b8` offset 0: `0x24aee4`
- virtual functions: `0x24aee4`(slot 0)

## ui::UsbRbmManager::UsbRbmMountHandler

- typeinfo `0x423ac8` (si) : uif::IMsgHandler
## ui::UsbRbmManager::UsbRbmMountHandler

- vtable `0x4239d0` offset 0: `0x24aef8`
- virtual functions: `0x24aef8`(slot 0)

## ui::UsbRbmManager::UsbRbmUnmountHandler

- typeinfo `0x423ad4` (si) : uif::IMsgHandler
## ui::UsbRbmManager::UsbRbmUnmountHandler

- vtable `0x4239e8` offset 0: `0x24af0c`
- virtual functions: `0x24af0c`(slot 0)

## ui::UsbRbmMonitor

- typeinfo `0x423d88` (si) : juce::Thread
## ui::UsbRbmMonitor

- vtable `0x423d58` offset 0: `0x24b234` `0x24b190` `0x24af70`
- virtual functions: `0x24af70`(slot 2) `0x24b190`(slot 1) `0x24b234`(slot 0)

## ui::UsbRbmMonitorCallback

- typeinfo `0x423aa8` (class)
## ui::UsbRbmMonitorCallback

- vtable `0x423988` offset 0: `0x24ac80`
- virtual functions: `0x24ac80`(slot 0)

## ui::UsbStorageManager

- typeinfo `0x424724` (vmi) : uif::IKeyHandler, uif::ILedStatServer, uif::IStandbyReqReciever, uif::IAutoStandbyPermitter, uif::UiTimer, ui::UsbMountCallback, ui::UsbCautionCallback, common::GpioCallback
## ui::UsbStorageManager

- vtable `0x424638` offset 0: `0x24dc60` `0x24e22c`
- vtable `0x4246ec` offset -128: `0x24dc28` `0x24e1f4` `0x2500c4`
- virtual functions: `0x24dc28`(slot 0) `0x24dc60`(slot 0) `0x24e1f4`(slot 1) `0x24e22c`(slot 1) `0x2500c4`(slot 2)

## ui::UsbStorageManager::CautionTimer

- typeinfo `0x424384` (si) : uif::UiTimer
## ui::UsbStorageManager::CautionTimer

- vtable `0x424290` offset 0: `0x251ddc`
- virtual functions: `0x251ddc`(slot 0)

## ui::UsbStorageManager::DbUmountHandler

- typeinfo `0x424330` (si) : uif::IMsgHandler
## ui::UsbStorageManager::DbUmountHandler

- vtable `0x4241e8` offset 0: `0x251fc8`
- virtual functions: `0x251fc8`(slot 0)

## ui::UsbStorageManager::RbmConnectHandler

- typeinfo `0x42436c` (si) : uif::IMsgHandler
## ui::UsbStorageManager::RbmConnectHandler

- vtable `0x424260` offset 0: `0x251ec0`
- virtual functions: `0x251ec0`(slot 0)

## ui::UsbStorageManager::RbmDisconnectHandler

- typeinfo `0x424378` (si) : uif::IMsgHandler
## ui::UsbStorageManager::RbmDisconnectHandler

- vtable `0x424278` offset 0: `0x2520fc`
- virtual functions: `0x2520fc`(slot 0)

## ui::UsbStorageManager::UnloadReqHandler

- typeinfo `0x42433c` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UnloadReqHandler

- vtable `0x424200` offset 0: `0x25213c`
- virtual functions: `0x25213c`(slot 0)

## ui::UsbStorageManager::UsbCautionHandler

- typeinfo `0x424360` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UsbCautionHandler

- vtable `0x424248` offset 0: `0x252070`
- virtual functions: `0x252070`(slot 0)

## ui::UsbStorageManager::UsbConnectHandler

- typeinfo `0x424348` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UsbConnectHandler

- vtable `0x424218` offset 0: `0x252048`
- virtual functions: `0x252048`(slot 0)

## ui::UsbStorageManager::UsbDisconnectHandler

- typeinfo `0x424354` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UsbDisconnectHandler

- vtable `0x424230` offset 0: `0x25205c`
- virtual functions: `0x25205c`(slot 0)

## ui::UsbStorageManager::UsbMountHandler

- typeinfo `0x424300` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UsbMountHandler

- vtable `0x424188` offset 0: `0x252034`
- virtual functions: `0x252034`(slot 0)

## ui::UsbStorageManager::UsbRemoveHandler

- typeinfo `0x424318` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UsbRemoveHandler

- vtable `0x4241b8` offset 0: `0x252084`
- virtual functions: `0x252084`(slot 0)

## ui::UsbStorageManager::UsbStopReqHandler

- typeinfo `0x424324` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UsbStopReqHandler

- vtable `0x4241d0` offset 0: `0x2520e8`
- virtual functions: `0x2520e8`(slot 0)

## ui::UsbStorageManager::UsbUmountHandler

- typeinfo `0x42430c` (si) : uif::IMsgHandler
## ui::UsbStorageManager::UsbUmountHandler

- vtable `0x4241a0` offset 0: `0x251f34`
- virtual functions: `0x251f34`(slot 0)

## ui::UsbStorageManagerMsgSet

- typeinfo `0x424390` (si) : uif::IDataSet
## ui::UsbStorageManagerMsgSet


## ui::Utility

- typeinfo `0x424c58` (si) : uif::ITreeViewer
## ui::Utility

- vtable `0x424c10` offset 0: `0x25a2a0` `0x25a218`
- virtual functions: `0x25a218`(slot 1) `0x25a2a0`(slot 0)

## ui::UtilityContents

- typeinfo `0x424ff8` (vmi) : juce::DeletedAtShutdown, ui::IWifiObserver
## ui::UtilityContents

- vtable `0x424f80` offset 0: `0x261178` `0x261928` `0x25a520` `0x25decc` `0x25a398`
- vtable `0x424f9c` offset -4: `0x261170` `0x261920` `0x25a518` `0x25a390`
- virtual functions: `0x25a390`(slot 3) `0x25a398`(slot 4) `0x25a518`(slot 2) `0x25a520`(slot 2) `0x25decc`(slot 3) `0x261170`(slot 0) `0x261178`(slot 0) `0x261920`(slot 1) `0x261928`(slot 1)

## ui::VersionTestMode

- typeinfo `0x4226e8` (si) : uif::ISpecialMode::ISubMode
## ui::VersionTestMode


## ui::VolumeTestMode

- typeinfo `0x422b24` (si) : uif::ISpecialMode::ISubMode
## ui::VolumeTestMode


## ui::Wifi

- typeinfo `0x41eb44` (vmi) : ui::IWifiProxy, uif::IKeyHandler, uif::ILedStatServer, ui::IReceptionForNETWORK, uif::IAutoStandbyPermitter, ui::UsbMountCallback, uif::UiTimer
## ui::Wifi

- vtable `0x41e9f0` offset 0: `0x20d9fc` `0x20db3c` `0x209e08` `0x209c34` `0x209ba0`
- vtable `0x41eb1c` offset -88: `0x20d9cc` `0x20db0c` `0x20d160`
- virtual functions: `0x209ba0`(slot 4) `0x209c34`(slot 3) `0x209e08`(slot 2) `0x20d160`(slot 2) `0x20d9cc`(slot 0) `0x20d9fc`(slot 0) `0x20db0c`(slot 1) `0x20db3c`(slot 1)

## ui::Wizard

- typeinfo `0x424e50` (vmi) : uif::IWizard, uif::ChannelSwitchable
## ui::Wizard

- vtable `0x424c70` offset 0: `0x25fa24` `0x25fb40`
- vtable `0x424cac` offset -76: `0x25fa1c` `0x25fb38` `0x25f6a8`
- virtual functions: `0x25f6a8`(slot 2) `0x25fa1c`(slot 0) `0x25fa24`(slot 0) `0x25fb38`(slot 1) `0x25fb40`(slot 1)

## ui::Wizard::AddressPage

- typeinfo `0x42abf4` (si) : uif::IWizard::INumericPage
## ui::Wizard::AddressPage

- vtable `0x42a940` offset 0: `0x29f77c` `0x29f900`
- vtable `0x42a97c` offset -20: `0x29f774` `0x29f8f8`
- virtual functions: `0x29f774`(slot 0) `0x29f77c`(slot 0) `0x29f8f8`(slot 1) `0x29f900`(slot 1)

## ui::Wizard::ConfirmPage

- typeinfo `0x429c48` (si) : ui::Wizard::ListPage
## ui::Wizard::ConfirmPage

- vtable `0x429b20` offset 0: `0x297aec` `0x298030`
- vtable `0x429b64` offset -20: `0x297ae4` `0x298028`
- virtual functions: `0x297ae4`(slot 0) `0x297aec`(slot 0) `0x298028`(slot 1) `0x298030`(slot 1)

## ui::Wizard::ConfirmPage::ItemNo

- typeinfo `0x429c60` (si) : ui::Wizard::ListItem
## ui::Wizard::ConfirmPage::ItemNo


## ui::Wizard::ConfirmPage::ItemYes

- typeinfo `0x429c54` (si) : ui::Wizard::ListItem
## ui::Wizard::ConfirmPage::ItemYes


## ui::Wizard::KeywordPage

- typeinfo `0x42ac1c` (si) : uif::IWizard::IKeywordPage
## ui::Wizard::KeywordPage

- vtable `0x42a9a8` offset 0: `0x29fb68` `0x29f9cc`
- vtable `0x42a9f4` offset -20: `0x29fb60` `0x29f9c4`
- virtual functions: `0x29f9c4`(slot 1) `0x29f9cc`(slot 1) `0x29fb60`(slot 0) `0x29fb68`(slot 0)

## ui::Wizard::ListItem

- typeinfo `0x429c14` (si) : uif::IWizard::IListItem
## ui::Wizard::ListItem


## ui::Wizard::ListPage

- typeinfo `0x42abc8` (si) : uif::IWizard::IListPage
## ui::Wizard::ListPage

- vtable `0x42ab10` offset 0: `0x2a0078` `0x29ff74`
- vtable `0x42ab54` offset -20: `0x2a0070` `0x29ff6c`
- virtual functions: `0x29ff6c`(slot 1) `0x29ff74`(slot 1) `0x2a0070`(slot 0) `0x2a0078`(slot 0)

## ui::Wizard::PasswordPage

- typeinfo `0x42ac44` (si) : ui::Wizard::KeywordPage
## ui::Wizard::PasswordPage

- vtable `0x42aa98` offset 0: `0x29fea8` `0x29fdd4`
- vtable `0x42aae4` offset -20: `0x29fea0` `0x29fdcc`
- virtual functions: `0x29fdcc`(slot 1) `0x29fdd4`(slot 1) `0x29fea0`(slot 0) `0x29fea8`(slot 0)

## ui::Wizard::PincodePage

- typeinfo `0x42ac6c` (si) : uif::IWizard::IKeywordPage
## ui::Wizard::PincodePage

- vtable `0x42aa20` offset 0: `0x29fc34` `0x29fd00`
- vtable `0x42aa6c` offset -20: `0x29fc2c` `0x29fcf8`
- virtual functions: `0x29fc2c`(slot 0) `0x29fc34`(slot 0) `0x29fcf8`(slot 1) `0x29fd00`(slot 1)

## ui::XFaderInnards

- typeinfo `0x420608` (si) : uif::IXFaderInnards
## ui::XFaderInnards


## ui::panel_protocol::Base

- typeinfo `0x420690` (class)
## ui::panel_protocol::Base

- vtable `0x420658` offset 0: `0x21aa90`
- virtual functions: `0x21aa90`(slot 0)

## ui::panel_protocol::SubRxData

- typeinfo `0x427260` (si) : ui::panel_protocol::Base
## ui::panel_protocol::SubRxData


## ui::panel_protocol::SubTxData

- typeinfo `0x420678` (si) : ui::panel_protocol::TxData
## ui::panel_protocol::SubTxData


## ui::panel_protocol::TxData

- typeinfo `0x420684` (si) : ui::panel_protocol::Base
## ui::panel_protocol::TxData


## ui::tPlayerStat

- typeinfo `0x421520` (class)
## ui::tPlayerStat


## ui::tPlayerStatEx

- typeinfo `0x421528` (si) : ui::tPlayerStat
## ui::tPlayerStatEx


## ui::utlitem::AdjustableValue

- typeinfo `0x425e58` (si) : ui::utlitem::BaseItem
## ui::utlitem::AdjustableValue

- vtable `0x425740` offset 0: `0x2647bc` `0x264d30`
- vtable `0x4257c4` offset -120: `0x2647b4` `0x264d28`
- virtual functions: `0x2647b4`(slot 0) `0x2647bc`(slot 0) `0x264d28`(slot 1) `0x264d30`(slot 1)

## ui::utlitem::AdjustableValueHolder

- typeinfo `0x424ea4` (si) : ui::utlitem::BaseItem
## ui::utlitem::AdjustableValueHolder

- vtable `0x424dc0` offset 0: `0x25fe5c` `0x25ffe8`
- vtable `0x424e3c` offset -120: `0x25fe54` `0x25ffe0`
- virtual functions: `0x25fe54`(slot 0) `0x25fe5c`(slot 0) `0x25ffe0`(slot 1) `0x25ffe8`(slot 1)

## ui::utlitem::BaseItem

- typeinfo `0x425c78` (vmi) : uif::ITreeViewer::Item, juce::DeletedAtShutdown
## ui::utlitem::BaseItem

- vtable `0x4252c0` offset 0: `0x25fca8` `0x260258`
- vtable `0x42533c` offset -120: `0x25fca0` `0x260250`
- virtual functions: `0x25fca0`(slot 0) `0x25fca8`(slot 0) `0x260250`(slot 1) `0x260258`(slot 1)

## ui::utlitem::ConfirmNo

- typeinfo `0x425cd8` (si) : ui::utlitem::BaseItem
## ui::utlitem::ConfirmNo

- vtable `0x425470` offset 0: `0x26450c` `0x264a70`
- vtable `0x4254ec` offset -120: `0x264504` `0x264a68`
- virtual functions: `0x264504`(slot 0) `0x26450c`(slot 0) `0x264a68`(slot 1) `0x264a70`(slot 1)

## ui::utlitem::ConfirmYes

- typeinfo `0x425cb4` (si) : ui::utlitem::BaseItem
## ui::utlitem::ConfirmYes

- vtable `0x4253e0` offset 0: `0x2643b4` `0x264bd0`
- vtable `0x42545c` offset -120: `0x2643ac` `0x264bc8`
- virtual functions: `0x2643ac`(slot 0) `0x2643b4`(slot 0) `0x264bc8`(slot 1) `0x264bd0`(slot 1)

## ui::utlitem::DbValueItem

- typeinfo `0x4251e0` (si) : ui::utlitem::SelectableItem
## ui::utlitem::DbValueItem

- vtable `0x425030` offset 0: `0x26514c` `0x2653fc`
- vtable `0x4250ac` offset -120: `0x265144` `0x2653f4`
- virtual functions: `0x265144`(slot 0) `0x26514c`(slot 0) `0x2653f4`(slot 1) `0x2653fc`(slot 1)

## ui::utlitem::IpAddress

- typeinfo `0x425f20` (si) : ui::utlitem::BaseItem
## ui::utlitem::IpAddress

- vtable `0x4258f8` offset 0: `0x25feec` `0x261d80`
- vtable `0x425974` offset -120: `0x25fee4` `0x261d78`
- virtual functions: `0x25fee4`(slot 0) `0x25feec`(slot 0) `0x261d78`(slot 1) `0x261d80`(slot 1)

## ui::utlitem::KeyRenewalInterval

- typeinfo `0x425e8c` (si) : ui::utlitem::AdjustableValue
## ui::utlitem::KeyRenewalInterval

- vtable `0x425a18` offset 0: `0x25fe2c` `0x261e28`
- vtable `0x425a9c` offset -120: `0x25fe24` `0x261e20`
- virtual functions: `0x25fe24`(slot 0) `0x25fe2c`(slot 0) `0x261e20`(slot 1) `0x261e28`(slot 1)

## ui::utlitem::Keyword

- typeinfo `0x425df8` (si) : ui::utlitem::BaseItem
## ui::utlitem::Keyword

- vtable `0x425620` offset 0: `0x25ff1c` `0x2602ec`
- vtable `0x4256a0` offset -120: `0x25ff14` `0x2602e4`
- virtual functions: `0x25ff14`(slot 0) `0x25ff1c`(slot 0) `0x2602e4`(slot 1) `0x2602ec`(slot 1)

## ui::utlitem::KeywordHolder

- typeinfo `0x425e28` (si) : ui::utlitem::BaseItem
## ui::utlitem::KeywordHolder

- vtable `0x4256b0` offset 0: `0x25ff88` `0x261ccc`
- vtable `0x42572c` offset -120: `0x25ff80` `0x261cc4`
- virtual functions: `0x25ff80`(slot 0) `0x25ff88`(slot 0) `0x261cc4`(slot 1) `0x261ccc`(slot 1)

## ui::utlitem::MacAddress

- typeinfo `0x425f4c` (si) : ui::utlitem::BaseItem
## ui::utlitem::MacAddress

- vtable `0x425988` offset 0: `0x25febc` `0x261db8`
- vtable `0x425a04` offset -120: `0x25feb4` `0x261db0`
- virtual functions: `0x25feb4`(slot 0) `0x25febc`(slot 0) `0x261db0`(slot 1) `0x261db8`(slot 1)

## ui::utlitem::ResetToDefault

- typeinfo `0x425d38` (si) : ui::utlitem::SelectableItem
## ui::utlitem::ResetToDefault

- vtable `0x425b40` offset 0: `0x260020` `0x261df0`
- vtable `0x425bbc` offset -120: `0x260018` `0x261de8`
- virtual functions: `0x260018`(slot 0) `0x260020`(slot 0) `0x261de8`(slot 1) `0x261df0`(slot 1)

## ui::utlitem::RkordboxbMobile

- typeinfo `0x425dd0` (si) : ui::utlitem::SelectableItem
## ui::utlitem::RkordboxbMobile

- vtable `0x425bd0` offset 0: `0x260050` `0x261c5c`
- vtable `0x425c4c` offset -120: `0x260048` `0x261c54`
- virtual functions: `0x260048`(slot 0) `0x260050`(slot 0) `0x261c54`(slot 1) `0x261c5c`(slot 1)

## ui::utlitem::RkordboxbMobileHolder

- typeinfo `0x425da0` (si) : ui::utlitem::BaseItem
## ui::utlitem::RkordboxbMobileHolder

- vtable `0x425590` offset 0: `0x264664` `0x264910`
- vtable `0x42560c` offset -120: `0x26465c` `0x264908`
- virtual functions: `0x26465c`(slot 0) `0x264664`(slot 0) `0x264908`(slot 1) `0x264910`(slot 1)

## ui::utlitem::SSID

- typeinfo `0x425ed4` (si) : ui::utlitem::Keyword
## ui::utlitem::SSID

- vtable `0x425ab0` offset 0: `0x260080` `0x261d04`
- vtable `0x425b30` offset -120: `0x260078` `0x261cfc`
- virtual functions: `0x260078`(slot 0) `0x260080`(slot 0) `0x261cfc`(slot 1) `0x261d04`(slot 1)

## ui::utlitem::Security

- typeinfo `0x425ef8` (si) : ui::utlitem::BaseItem
## ui::utlitem::Security

- vtable `0x425868` offset 0: `0x25ff58` `0x261d48`
- vtable `0x4258e4` offset -120: `0x25ff50` `0x261d40`
- virtual functions: `0x25ff50`(slot 0) `0x25ff58`(slot 0) `0x261d40`(slot 1) `0x261d48`(slot 1)

## ui::utlitem::SelectableChannelNo

- typeinfo `0x4251f8` (si) : ui::utlitem::SelectableItem
## ui::utlitem::SelectableChannelNo

- vtable `0x425150` offset 0: `0x26425c` `0x264fec`
- vtable `0x4251cc` offset -120: `0x264254` `0x264fe4`
- virtual functions: `0x264254`(slot 0) `0x26425c`(slot 0) `0x264fe4`(slot 1) `0x264fec`(slot 1)

## ui::utlitem::SelectableItem

- typeinfo `0x425d08` (si) : ui::utlitem::BaseItem
## ui::utlitem::SelectableItem

- vtable `0x425350` offset 0: `0x25fe8c` `0x26027c`
- vtable `0x4253cc` offset -120: `0x25fe84` `0x260274`
- virtual functions: `0x25fe84`(slot 0) `0x25fe8c`(slot 0) `0x260274`(slot 1) `0x26027c`(slot 1)

## ui::utlitem::SelectableNumeric

- typeinfo `0x4251ec` (si) : ui::utlitem::SelectableItem
## ui::utlitem::SelectableNumeric

- vtable `0x4250c0` offset 0: `0x2652a4` `0x264e8c`
- vtable `0x42513c` offset -120: `0x26529c` `0x264e84`
- virtual functions: `0x264e84`(slot 1) `0x264e8c`(slot 1) `0x26529c`(slot 0) `0x2652a4`(slot 0)

## ui::utlitem::WLanMode

- typeinfo `0x425eb0` (si) : ui::utlitem::BaseItem
## ui::utlitem::WLanMode

- vtable `0x4257d8` offset 0: `0x25ffb8` `0x261c94`
- vtable `0x425854` offset -120: `0x25ffb0` `0x261c8c`
- virtual functions: `0x25ffb0`(slot 0) `0x25ffb8`(slot 0) `0x261c8c`(slot 1) `0x261c94`(slot 1)

## ui::utlitem::WizardEntranceItem

- typeinfo `0x425d6c` (si) : ui::utlitem::BaseItem
## ui::utlitem::WizardEntranceItem

- vtable `0x425500` offset 0: `0x25fdfc` `0x2602b4`
- vtable `0x42557c` offset -120: `0x25fdf4` `0x2602ac`
- virtual functions: `0x25fdf4`(slot 0) `0x25fdfc`(slot 0) `0x2602ac`(slot 1) `0x2602b4`(slot 1)

## uif::ChannelSwitchable

- typeinfo `0x424e70` (class)
## uif::ChannelSwitchable

- vtable `0x424cc0` offset 0: `0x25f484`
- virtual functions: `0x25f484`(slot 0)

## uif::FilePath

- typeinfo `0x422140` (class)
## uif::FilePath

- vtable `0x422130` offset 0: `0x237d0c`
- virtual functions: `0x237d0c`(slot 0)

## uif::FixedAddressArray<uif::IKeyManager::PressedKey>

- typeinfo `0x426c48` (class)
## uif::FixedAddressArray<uif::IKeyManager::PressedKey>

- vtable `0x426c28` offset 0: `0x275380` `0x27544c`
- virtual functions: `0x275380`(slot 0) `0x27544c`(slot 1)

## uif::IAutoStandbyPermitter

- typeinfo `0x41e584` (class)
## uif::IAutoStandbyPermitter

- vtable `0x41e470` offset 0: `0x20d8a0`
- virtual functions: `0x20d8a0`(slot 0)

## uif::IDataSet

- typeinfo `0x41e5a4` (class)
## uif::IDataSet


## uif::IDisplaySetting

- typeinfo `0x424868` (class)
## uif::IDisplaySetting


## uif::IInnards

- typeinfo `0x4201a8` (si) : uif::UiObject
## uif::IInnards


## uif::IKeyHandler

- typeinfo `0x41e568` (si) : uif::UiObject
## uif::IKeyHandler


## uif::IKeyInput

- typeinfo `0x426c38` (class)
## uif::IKeyInput


## uif::IKeyManager

- typeinfo `0x42b0ec` (vmi) : uif::UiObject, uif::IPressedKeyServer, uif::UiTimer
## uif::IKeyManager

- vtable `0x42b080` offset 0: `0x275530` `0x275758` `0x2a47c0` `0xecc4` `0x2a49c8` `0x2a4b4c` `0x2a4928` `0x2a4e84` `0xecc4`
- vtable `0x42b0c0` offset -56: `0x275520` `0x275748` `0x2a4b44`
- virtual functions: `0x275520`(slot 0) `0x275530`(slot 0) `0x275748`(slot 1) `0x275758`(slot 1) `0x2a47c0`(slot 2) `0x2a4928`(slot 6) `0x2a49c8`(slot 4) `0x2a4b44`(slot 2) `0x2a4b4c`(slot 5) `0x2a4e84`(slot 7)

## uif::IKeyManager::KeyMsgHandler

- typeinfo `0x42afb0` (si) : uif::IMsgHandler
## uif::IKeyManager::KeyMsgHandler

- vtable `0x42af20` offset 0: `0x2a5c00`
- virtual functions: `0x2a5c00`(slot 0)

## uif::IKeyManager::KeyMsgHandler::DataSet

- typeinfo `0x42afc8` (si) : uif::IDataSet
## uif::IKeyManager::KeyMsgHandler::DataSet


## uif::IKeyManager::PostInitHandler

- typeinfo `0x42afbc` (si) : uif::IMsgHandler
## uif::IKeyManager::PostInitHandler


## uif::IKeyManager::PressedKey

- typeinfo `0x42afd4` (si) : uif::UiTimer
## uif::IKeyManager::PressedKey

- vtable `0x42af98` offset 0: `0x2a5e04`
- virtual functions: `0x2a5e04`(slot 0)

## uif::ILangSetting

- typeinfo `0x420078` (class)
## uif::ILangSetting


## uif::ILedStatServer

- typeinfo `0x41e574` (class)
## uif::ILedStatServer


## uif::IListViewer

- typeinfo `0x426614` (si) : uif::IViewer
## uif::IListViewer

- vtable `0x4265a8` offset 0: `0x2704a8` `0x270560`
- virtual functions: `0x2704a8`(slot 0) `0x270560`(slot 1)

## uif::IMasterInnards

- typeinfo `0x426dd8` (si) : uif::IInnards
## uif::IMasterInnards


## uif::IMicInnards

- typeinfo `0x4201b4` (si) : uif::IInnards
## uif::IMicInnards


## uif::IMixerChInnards

- typeinfo `0x4204a8` (si) : uif::IInnards
## uif::IMixerChInnards

- vtable `0x420450` offset 0: `0x219570`
- virtual functions: `0x219570`(slot 0)

## uif::IMixerSetting

- typeinfo `0x424878` (class)
## uif::IMixerSetting


## uif::IMsgHandler

- typeinfo `0x41e59c` (class)
## uif::IMsgHandler

- vtable `0x41e4b8` offset 0: `0xecc4`

## uif::IMultiLingualMsg

- typeinfo `0x424e84` (class)
## uif::IMultiLingualMsg


## uif::IPlayerInnards

- typeinfo `0x421e50` (si) : uif::IInnards
## uif::IPlayerInnards

- vtable `0x421d18` offset 0: `0x236c60`
- virtual functions: `0x236c60`(slot 0)

## uif::IPlayerSetting

- typeinfo `0x424870` (class)
## uif::IPlayerSetting

- vtable `0x4247d0` offset 0: `0x257a3c`
- virtual functions: `0x257a3c`(slot 0)

## uif::IPowerManager

- typeinfo `0x41f628` (vmi) : uif::IViewer, uif::ILedStatServer, uif::UiTimer
## uif::IPowerManager

- vtable `0x41f5a0` offset 0: `0x2114c8` `0x2115cc` `0x21050c` `0x2111a0`
- vtable `0x41f5fc` offset -72: `0x2114b8` `0x2115bc` `0x211750`
- virtual functions: `0x21050c`(slot 2) `0x2111a0`(slot 3) `0x2114b8`(slot 0) `0x2114c8`(slot 0) `0x2115bc`(slot 1) `0x2115cc`(slot 1) `0x211750`(slot 2)

## uif::IPowerSetting

- typeinfo `0x424860` (class)
## uif::IPowerSetting


## uif::IPressedKeyServer

- typeinfo `0x426c40` (class)
## uif::IPressedKeyServer

- vtable `0x426c10` offset 0: `0x27526c`
- virtual functions: `0x27526c`(slot 0)

## uif::IScreenSaverManager

- typeinfo `0x41f66c` (vmi) : uif::UiObject, uif::UiTimer
## uif::IScreenSaverManager

- vtable `0x41f570` offset 0: `0x2112cc` `0x211340` `0xecc4` `0x20fb1c`
- vtable `0x41f588` offset -48: `0x2112c4` `0x211338` `0x20fb14`
- virtual functions: `0x20fb14`(slot 2) `0x20fb1c`(slot 3) `0x2112c4`(slot 0) `0x2112cc`(slot 0) `0x211338`(slot 1) `0x211340`(slot 1)

## uif::IScreenSaverPermitter

- typeinfo `0x421510` (class)
## uif::IScreenSaverPermitter

- vtable `0x421020` offset 0: `0x22fe90` `0x22ff24` `0xecc4`
- virtual functions: `0x22fe90`(slot 0) `0x22ff24`(slot 1)

## uif::ISetting

- typeinfo `0x424858` (class)
## uif::ISetting

- vtable `0x424778` offset 0: `0x257894`
- virtual functions: `0x257894`(slot 0)

## uif::ISpecialMode

- typeinfo `0x422aa4` (vmi) : uif::IKeyHandler, uif::ILedStatServer
## uif::ISpecialMode

- vtable `0x4223f0` offset 0: `0x23ea84` `0x23eb5c`
- vtable `0x422410` offset -56: `0x23ea7c` `0x23eb54` `0xecc4` `0x23cdb4`
- virtual functions: `0x23cdb4`(slot 3) `0x23ea7c`(slot 0) `0x23ea84`(slot 0) `0x23eb54`(slot 1) `0x23eb5c`(slot 1)

## uif::ISpecialMode::ISubMode

- typeinfo `0x422adc` (vmi) : uif::IKeyHandler, uif::ILedStatServer
## uif::ISpecialMode::ISubMode


## uif::ISpecialMode::Viewer

- typeinfo `0x422b78` (si) : uif::IViewer
## uif::ISpecialMode::Viewer

- vtable `0x4229a0` offset 0: `0x23e754` `0x23e7d4`
- virtual functions: `0x23e754`(slot 0) `0x23e7d4`(slot 1)

## uif::ISpecialModeSwitcher

- typeinfo `0x41f234` (class)
## uif::ISpecialModeSwitcher


## uif::IStandbyReqReciever

- typeinfo `0x4242f0` (class)
## uif::IStandbyReqReciever

- vtable `0x424158` offset 0: `0x251a80`
- virtual functions: `0x251a80`(slot 0)

## uif::ITrackInfo

- typeinfo `0x422238` (class)
## uif::ITrackInfo


## uif::ITreeViewer

- typeinfo `0x42666c` (si) : uif::IViewer
## uif::ITreeViewer

- vtable `0x426620` offset 0: `0x2708ac` `0x27092c`
- virtual functions: `0x2708ac`(slot 0) `0x27092c`(slot 1)

## uif::ITreeViewer::Item

- typeinfo `0x424e98` (si) : uif::IListViewer
## uif::ITreeViewer::Item

- vtable `0x424d50` offset 0: `0x25fbd4` `0x2600b4`
- virtual functions: `0x25fbd4`(slot 0) `0x2600b4`(slot 1)

## uif::IViewer

- typeinfo `0x41f948` (si) : uif::IKeyHandler
## uif::IViewer

- vtable `0x41f910` offset 0: `0x211438` `0x2116c8`
- virtual functions: `0x211438`(slot 0) `0x2116c8`(slot 1)

## uif::IViewer::ViewSetter

- typeinfo `0x41f468` (si) : uif::IMsgHandler
## uif::IViewer::ViewSetter

- vtable `0x41f450` offset 0: `0x2113b4`
- virtual functions: `0x2113b4`(slot 0)

## uif::IWizard

- typeinfo `0x424e78` (si) : uif::IViewer
## uif::IWizard

- vtable `0x424cd8` offset 0: `0x25f99c` `0x25fab0`
- virtual functions: `0x25f99c`(slot 0) `0x25fab0`(slot 1)

## uif::IWizard::ExitPage

- typeinfo `0x42a4a8` (si) : uif::IWizard::IPage
## uif::IWizard::ExitPage


## uif::IWizard::IKeywordPage

- typeinfo `0x42a7f8` (vmi) : uif::IWizard::IPage, uif::IViewer
## uif::IWizard::IKeywordPage

- vtable `0x42a760` offset 0: `0x29f604` `0x29faa0` `0xecc4` `0x29edf0`
- vtable `0x42a7ac` offset -20: `0x29f5fc` `0x29fa98`
- virtual functions: `0x29edf0`(slot 3) `0x29f5fc`(slot 0) `0x29f604`(slot 0) `0x29fa98`(slot 1) `0x29faa0`(slot 1)

## uif::IWizard::IListItem

- typeinfo `0x429c0c` (class)
## uif::IWizard::IListItem

- vtable `0x429a20` offset 0: `0x297574`
- virtual functions: `0x297574`(slot 0)

## uif::IWizard::IListPage

- typeinfo `0x429c28` (vmi) : uif::IWizard::IPage, uif::IListViewer
## uif::IWizard::IListPage

- vtable `0x429a88` offset 0: `0x297c08` `0x297e1c` `0xecc4` `0x2975d0` `0x2975ec` `0x2977b8` `0x297528` `0xecc4` `0x297610` `0x297620` `0x297630` `0x297650` `0x2977f0` `0x297910`
- vtable `0x429ac8` offset -20: `0x297c00` `0x297e14`
- virtual functions: `0x297528`(slot 6) `0x2975d0`(slot 3) `0x2975ec`(slot 4) `0x297610`(slot 8) `0x297620`(slot 9) `0x297630`(slot 10) `0x297650`(slot 11) `0x2977b8`(slot 5) `0x2977f0`(slot 12) `0x297910`(slot 13) `0x297c00`(slot 0) `0x297c08`(slot 0) `0x297e14`(slot 1) `0x297e1c`(slot 1)

## uif::IWizard::INumericPage

- typeinfo `0x42a7d8` (vmi) : uif::IWizard::IPage, uif::IViewer
## uif::IWizard::INumericPage

- vtable `0x42a6f8` offset 0: `0x29f6c4` `0x29f840` `0xecc4` `0x29ed14`
- vtable `0x42a734` offset -20: `0x29f6bc` `0x29f838`
- virtual functions: `0x29ed14`(slot 3) `0x29f6bc`(slot 0) `0x29f6c4`(slot 0) `0x29f838`(slot 1) `0x29f840`(slot 1)

## uif::IWizard::IPage

- typeinfo `0x429c20` (class)
## uif::IWizard::IPage

- vtable `0x429a60` offset 0: `0x297510`
- virtual functions: `0x297510`(slot 0)

## uif::IXFaderInnards

- typeinfo `0x4205a8` (si) : uif::IInnards
## uif::IXFaderInnards

- vtable `0x420588` offset 0: `0x21a2e0`
- virtual functions: `0x21a2e0`(slot 0)

## uif::Illuminator

- typeinfo `0x42aef4` (vmi) : uif::ISpecialMode, juce::Thread, uif::IAutoStandbyPermitter
## uif::Illuminator

- vtable `0x42ae70` offset 0: `0x2a3fc0` `0x2a4170`
- vtable `0x42aecc` offset -140: `0x2a3fa8` `0x2a4158` `0x2a3e7c`
- virtual functions: `0x2a3e7c`(slot 2) `0x2a3fa8`(slot 0) `0x2a3fc0`(slot 0) `0x2a4158`(slot 1) `0x2a4170`(slot 1)

## uif::LedManager

- typeinfo `0x4236fc` (si) : uif::UiObject
## uif::LedManager

- vtable `0x4236b8` offset 0: `0x248978` `0x248b30`
- virtual functions: `0x248978`(slot 0) `0x248b30`(slot 1)

## uif::MixerSkeleton

- typeinfo `0x4269c8` (vmi) : uif::IKeyHandler, uif::ILedStatServer
## uif::MixerSkeleton

- vtable `0x426918` offset 0: `0x216f54` `0x2170fc`
- vtable `0x426998` offset -56: `0x216f4c` `0x2170f4` `0x271200` `0x216d98`
- virtual functions: `0x216d98`(slot 3) `0x216f4c`(slot 0) `0x216f54`(slot 0) `0x2170f4`(slot 1) `0x2170fc`(slot 1) `0x271200`(slot 2)

## uif::MixerSkeleton::ChFaderCurveHandler

- typeinfo `0x426798` (si) : uif::IMsgHandler
## uif::MixerSkeleton::ChFaderCurveHandler


## uif::MixerSkeleton::EqModeHandler

- typeinfo `0x42678c` (si) : uif::IMsgHandler
## uif::MixerSkeleton::EqModeHandler


## uif::MixerSkeleton::MasterAttHandler

- typeinfo `0x4267a4` (si) : uif::IMsgHandler
## uif::MixerSkeleton::MasterAttHandler

- vtable `0x4266f0` offset 0: `0x272840`
- virtual functions: `0x272840`(slot 0)

## uif::MixerSkeleton::MixerModeHandler

- typeinfo `0x426768` (si) : uif::IMsgHandler
## uif::MixerSkeleton::MixerModeHandler


## uif::MixerSkeleton::OnAirHandler

- typeinfo `0x4267b0` (si) : uif::IMsgHandler
## uif::MixerSkeleton::OnAirHandler


## uif::MixerSkeleton::PcModeHandler

- typeinfo `0x426774` (si) : uif::IMsgHandler
## uif::MixerSkeleton::PcModeHandler

- vtable `0x426690` offset 0: `0x2725cc`
- virtual functions: `0x2725cc`(slot 0)

## uif::MixerSkeleton::PcModeHandler::DataSet

- typeinfo `0x4267bc` (si) : uif::IDataSet
## uif::MixerSkeleton::PcModeHandler::DataSet


## uif::MixerSkeleton::RecReqHandler

- typeinfo `0x426780` (si) : uif::IMsgHandler
## uif::MixerSkeleton::RecReqHandler

- vtable `0x4266a8` offset 0: `0x27267c`
- virtual functions: `0x27267c`(slot 0)

## uif::MsgManager

- typeinfo `0x41ffe0` (class)
## uif::MsgManager

- vtable `0x41ffc0` offset 0: `0x21451c`
- virtual functions: `0x21451c`(slot 0)

## uif::MultiLingualMsg

- typeinfo `0x426f8c` (si) : uif::IMultiLingualMsg
## uif::MultiLingualMsg

- vtable `0x426f68` offset 0: `0x281054` `0x28125c` `0x2813f0` `0x281304` `0x2810f4`
- virtual functions: `0x281054`(slot 0) `0x2810f4`(slot 4) `0x28125c`(slot 1) `0x281304`(slot 3) `0x2813f0`(slot 2)

## uif::PlayerSkeleton

- typeinfo `0x41ffa0` (vmi) : uif::IKeyHandler, uif::ILedStatServer
## uif::PlayerSkeleton

- vtable `0x41fef8` offset 0: `0x2133f8` `0x213aac`
- vtable `0x41ff70` offset -56: `0x2133f0` `0x213aa4` `0x211804` `0x213690`
- virtual functions: `0x211804`(slot 2) `0x2133f0`(slot 0) `0x2133f8`(slot 0) `0x213690`(slot 3) `0x213aa4`(slot 1) `0x213aac`(slot 1)

## uif::PlayerSkeleton::ACueLvHandler

- typeinfo `0x41fba4` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::ACueLvHandler

- vtable `0x41f9a0` offset 0: `0x213d38`
- virtual functions: `0x213d38`(slot 0)

## uif::PlayerSkeleton::AutoPlayModeHandler

- typeinfo `0x41fbe0` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::AutoPlayModeHandler


## uif::PlayerSkeleton::BeatDiffHandler

- typeinfo `0x41fbf8` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::BeatDiffHandler

- vtable `0x41fa48` offset 0: `0x213f4c`
- virtual functions: `0x213f4c`(slot 0)

## uif::PlayerSkeleton::DisconnectHandler

- typeinfo `0x41fbec` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::DisconnectHandler

- vtable `0x41fa30` offset 0: `0x213ecc`
- virtual functions: `0x213ecc`(slot 0)

## uif::PlayerSkeleton::DisconnectHandler::DataSet

- typeinfo `0x41fc28` (si) : uif::IDataSet
## uif::PlayerSkeleton::DisconnectHandler::DataSet


## uif::PlayerSkeleton::EmergencyReqHandler

- typeinfo `0x41fb98` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::EmergencyReqHandler

- vtable `0x41f988` offset 0: `0x213734`
- virtual functions: `0x213734`(slot 0)

## uif::PlayerSkeleton::EmergencyReqHandler::DataSet

- typeinfo `0x41fc10` (si) : uif::IDataSet
## uif::PlayerSkeleton::EmergencyReqHandler::DataSet


## uif::PlayerSkeleton::LoadReqHandler

- typeinfo `0x41fb80` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::LoadReqHandler

- vtable `0x41f958` offset 0: `0x213d24`
- virtual functions: `0x213d24`(slot 0)

## uif::PlayerSkeleton::LoopSliceHandler

- typeinfo `0x41fbd4` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::LoopSliceHandler


## uif::PlayerSkeleton::MuteHandler

- typeinfo `0x41fbb0` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::MuteHandler

- vtable `0x41f9b8` offset 0: `0x213e30`
- virtual functions: `0x213e30`(slot 0)

## uif::PlayerSkeleton::MuteHandler::DataSet

- typeinfo `0x41fc1c` (si) : uif::IDataSet
## uif::PlayerSkeleton::MuteHandler::DataSet


## uif::PlayerSkeleton::PcModeHandler

- typeinfo `0x41fbbc` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::PcModeHandler

- vtable `0x41f9d0` offset 0: `0x213e8c`
- virtual functions: `0x213e8c`(slot 0)

## uif::PlayerSkeleton::UnloadReqHandler

- typeinfo `0x41fb8c` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::UnloadReqHandler

- vtable `0x41f970` offset 0: `0x2136bc`
- virtual functions: `0x2136bc`(slot 0)

## uif::PlayerSkeleton::UnloadReqHandler::DataSet

- typeinfo `0x41fc04` (si) : uif::IDataSet
## uif::PlayerSkeleton::UnloadReqHandler::DataSet


## uif::PlayerSkeleton::VinylSpeedHandler

- typeinfo `0x41fbc8` (si) : uif::IMsgHandler
## uif::PlayerSkeleton::VinylSpeedHandler


## uif::SingleIntDataSet

- typeinfo `0x41e5ac` (si) : uif::IDataSet
## uif::SingleIntDataSet


## uif::SingleLingualMsg

- typeinfo `0x424e8c` (si) : uif::IMultiLingualMsg
## uif::SingleLingualMsg

- vtable `0x424d30` offset 0: `0x25f658`
- virtual functions: `0x25f658`(slot 0)

## uif::UiObject

- typeinfo `0x3930b8` (class)
## uif::UiObject

- vtable `0x3930a8` offset 0: `0xb6340`
- virtual functions: `0xb6340`(slot 0)

## uif::UiTimer

- typeinfo `0x41e594` (class)
## uif::UiTimer

- vtable `0x41e4a0` offset 0: `0x20d86c`
- virtual functions: `0x20d86c`(slot 0)

