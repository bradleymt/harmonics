/*
	Header file intended to provide real time synthesis using windows sound hardware

	File makes 16-bit PCM in Mono

	Props to the One Lone Coder for providing a similar header file that I used to help create this one
	I attempted to follow his tutorial, but had several implementation issues and ultimately decided to rebuild from the ground up using his file as a framework
	Github link: https://github.com/OneLoneCoder/synth/blob/master/olcNoiseMaker.h

	I'm a novice programmer and student of harmonics/audio hardware so use at your own risk
*/
#pragma once

#include <windows.h>
#include <mmsystem.h>
#include  <cstdint>
#include <atomic>
#include <vector>
#include <mutex>

//Link winmm.lib to function properly
#pragma comment(lib, "winmm.lib")

class Synth
{
public:
	struct Voice { //Struct for voice for polyphony
		double freq = 0.0;
		double phase = 0.0;
		double amp = 0.0;
		bool active = false;
	};

	//Set Sample rate at 44.1 kHz and buffer size of 50 ms
	Synth(uint32_t sampleRate = 44100, uint32_t bufferMS = 50, size_t maxVoices = 16);

	//Destruct synth to clean up resources
	~Synth();

	//Opens defualt audio output device and returns MMSYSERR_NOERROR on success
	MMRESULT open();

	//Start continuous audio playback and fill buffers
	MMRESULT start();

	//Stop playback and reset device
	MMRESULT stop();

	//Close device and free resources
	void close();

	//Wave oscillator controls
	void noteOn(double freqHz, double amp = 0.15); //Set note freqeuncy and amplitude
	void noteOff(double freqHz); //Stop playing note
	void allNotesOff();

	void setSampleRate(uint32_t sampleRate); //Only change sample rateif fully stopped

	//Check running state of audio
	bool isRunning() const;

private:
	//Internal implementation details
	uint32_t m_sampleRate;
	uint32_t m_bufferMs;
	uint32_t m_bufferSamples; //Samples per buffer
	uint32_t m_bytesPerSample; //For 16 bit mono = 2
	uint32_t m_bufferBytes; //Bytes per buffer

	HWAVEOUT m_hWaveOut; //Handle waveOut device
	WAVEHDR m_waveHDR[2]; //two headers for double buffering
	uint8_t * m_buffers[2]; //Raw Buffer mem

	std::atomic<bool> m_running; //true while streaming audio
	std::vector<Voice> m_voices; //Collection of voices
	std::mutex m_voiceMutex; //What voices are playing

	size_t m_nextVoice;

	//Fill WAVEHDR buffer with PCM samples from the oscillator
	void fillBuffer(WAVEHDR* hdr);

	//Callback from static waveOUTPRoc w/ instance from dwInstance
	static void CALLBACK waveOutProc(HWAVEOUT hwo, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2);

	//Instance method called by static callback
	void onBufferDone(WAVEHDR* hdr);

	//Non-copyable
	Synth(const Synth&) = delete;
	Synth& operator = (const Synth&) = delete;
};

