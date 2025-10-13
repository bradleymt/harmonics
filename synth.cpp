//Implementation file for synth header file
#include "synth.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <algorithm>

//constants
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

Synth::Synth(uint32_t sampleRate, uint32_t bufferMs, size_t maxVoices)
	: m_sampleRate(sampleRate),
	m_bufferMs(bufferMs),
	m_bytesPerSample(2), //16 bit mono uses 2 bytes/sample
	m_hWaveOut(nullptr),
	m_running(false),
	m_nextVoice(0)
{
	//Compute samples and bytes per buffer
	m_bufferSamples = static_cast<uint32_t>((m_sampleRate * m_bufferMs) / 1000);
	if (m_bufferSamples == 0)
	{
		m_bufferSamples = 1;
	}
	m_bufferBytes = m_bufferSamples * m_bytesPerSample;

	//allocate buffers
	m_buffers[0] = new uint8_t[m_bufferBytes];
	m_buffers[1] = new uint8_t[m_bufferBytes];

	//Set mem to 0
	std::memset(m_buffers[0], 0, m_bufferBytes);
	std::memset(m_buffers[1], 0, m_bufferBytes);

	//Initialize WAVEHDRs
	std::memset(&m_waveHDR[0], 0, sizeof(WAVEHDR));
	std::memset(&m_waveHDR[1], 0, sizeof(WAVEHDR));
	m_waveHDR[0].lpData = reinterpret_cast<LPSTR>(m_buffers[0]);
	m_waveHDR[0].dwBufferLength = m_bufferBytes;
	m_waveHDR[1].lpData = reinterpret_cast<LPSTR>(m_buffers[1]);
	m_waveHDR[1].dwBufferLength = m_bufferBytes;

	m_voices.resize(maxVoices);
}

Synth::~Synth()
{
	stop();
	close();
	delete[] m_buffers[0];
	delete[] m_buffers[1];
}

MMRESULT Synth::open()
{
	if (m_hWaveOut)
	{
		return MMSYSERR_NOERROR; //Already open
	}

	WAVEFORMATEX wfx = {};
	wfx.wFormatTag = WAVE_FORMAT_PCM; //PCM format
	wfx.nChannels = 1; //For mono audio
	wfx.nSamplesPerSec = m_sampleRate;
	wfx.wBitsPerSample = 16; //For 16 bit audio
	wfx.nBlockAlign = (wfx.wBitsPerSample / 8) * wfx.nChannels;
	wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

	//We open the defualt waveform-audio device and pass the instance pointer from dwInstance to alllow for static callback
	MMRESULT result = waveOutOpen(&m_hWaveOut, WAVE_MAPPER, &wfx, reinterpret_cast<DWORD_PTR>(&Synth::waveOutProc), reinterpret_cast<DWORD_PTR>(this), CALLBACK_FUNCTION);

	return result;
}

MMRESULT Synth::start()
{
	if (!m_hWaveOut)
	{
		MMRESULT r = open();
		if (r != MMSYSERR_NOERROR)
		{
			return r;
		}
	}

	if (m_running.load())
	{
		return MMSYSERR_NOERROR; //Already running
	}

	//Prepare headers
	MMRESULT r1 = waveOutPrepareHeader(m_hWaveOut, &m_waveHDR[0], sizeof(WAVEHDR));
	if (r1 != MMSYSERR_NOERROR)
	{
		return r1;
	}
	MMRESULT r2 = waveOutPrepareHeader(m_hWaveOut, &m_waveHDR[1], sizeof(WAVEHDR));
	if (r2 != MMSYSERR_NOERROR)
	{
		waveOutUnprepareHeader(m_hWaveOut, &m_waveHDR[0], sizeof(WAVEHDR));
		return r2;
	}

	//Fill both buffers and write them to the device to start streaming audio
	fillBuffer(&m_waveHDR[0]);
	fillBuffer(&m_waveHDR[1]);

	m_running.store(true);

	MMRESULT w1 = waveOutWrite(m_hWaveOut, &m_waveHDR[0], sizeof(WAVEHDR));
	MMRESULT w2 = waveOutWrite(m_hWaveOut, &m_waveHDR[1], sizeof(WAVEHDR));

	if (w1 != MMSYSERR_NOERROR)
	{
		m_running.store(false);
		return w1;
	}
	if (w2 != MMSYSERR_NOERROR)
	{

	}

	return MMSYSERR_NOERROR;
}

MMRESULT Synth::stop()
{
	if (!m_hWaveOut)
	{
		return MMSYSERR_NOERROR;
	}
	if (!m_running.load())
	{
		return MMSYSERR_NOERROR;
	}
	
	//Stop playback and reset, aborting pedning bufffers and causingWOM_DONE for them
	MMRESULT res = waveOutReset(m_hWaveOut);
	m_running.store(false);

	//Sleep fxn to allow callbacks to complete
	Sleep(20);

	//Unprepare headers
	waveOutUnprepareHeader(m_hWaveOut, &m_waveHDR[0], sizeof(WAVEHDR));
	waveOutUnprepareHeader(m_hWaveOut, &m_waveHDR[1], sizeof(WAVEHDR));

	return res;
}

void Synth::close()
{
	if (m_hWaveOut)
	{
		stop(); //Ensure program is stopped
		waveOutClose(m_hWaveOut);
		m_hWaveOut = nullptr;
	}
}

void Synth::noteOn(double freqHz, double amp) //Turn our note on
{
	std::lock_guard<std::mutex> lock(m_voiceMutex);
	
	auto it = std::find_if(m_voices.begin(), m_voices.end(), [](Voice& v) {return !v.active;});
	
	if (it != m_voices.end())
	{
		it->freq = freqHz;
		it->amp = amp;
		it->phase = 0.0;
		it->active = true;
		return;
	}

	Voice& v = m_voices[m_nextVoice];
	v.freq = freqHz;
	v.amp = amp;
	v.phase = 0;
	v.active = true;
	m_nextVoice = (m_nextVoice + 1) % m_voices.size();
}

void Synth::noteOff(double freqHz) //Turn our note off
{
	std::lock_guard<std::mutex> lock(m_voiceMutex);
	for (auto& v : m_voices)
	{
		if (v.active && fabs(v.freq - freqHz) < 1.0)
		{
			v.active = false;
			v.amp = 0.0;
		}
	}
}

void Synth::allNotesOff() //Turn all notes off
{
	std::lock_guard<std::mutex> lock(m_voiceMutex);
	for (auto& v : m_voices)
	{
		v.active = false;
	}
}

bool Synth::isRunning() const //Check if a note is active
{
	return m_running.load();
}

void Synth::setSampleRate(uint32_t sampleRate)
{
	if (m_running.load())
	{
		//Unsafe to change sample rate while running, stop first then set the rate rather than changin it while running
		return;
	}

	m_sampleRate = sampleRate;
	m_bufferSamples = static_cast<uint32_t>((m_sampleRate * m_bufferMs) / 1000);
	m_bufferBytes = m_bufferSamples * m_bytesPerSample;
}

void Synth::fillBuffer(WAVEHDR* hdr)
{
	//Function to fill WAVEHDR buffer with 16 bit signed PCM samples from oscillator, assuming mono w/ 16 bit samples

	//# of samples to write
	int16_t* out = reinterpret_cast<int16_t*>(hdr->lpData);
	uint32_t samples = m_bufferSamples;

	for (uint32_t i = 0; i < samples; ++i)
	{
		double mix = 0.0;
		std::lock_guard<std::mutex> lock(m_voiceMutex);

		for (auto& v : m_voices)
		{
			if (!v.active)
			{
				continue;
			}

			double s = 2.0 * (v.phase / (2.0 * M_PI)) - 1.0; //Sawtooth wave
			mix += s * v.amp;
			v.phase += (2.0 * M_PI * v.freq) / m_sampleRate;

			if (v.phase >= 2.0 * M_PI)
			{
				v.phase -= 2.0 * M_PI;
			}
		}

		if (mix > 1.0)
		{
			mix = 1.0;
		}

		if (mix < -1.0)
		{
			mix = -1.0;
		}

		out[i] = static_cast<int16_t>(mix * 32767);
	}

	//Set header fields for waveOut
	hdr->dwBufferLength = m_bufferBytes;
	hdr->dwBytesRecorded = m_bufferBytes;
	hdr->dwFlags &= ~WHDR_DONE; //Mark as not done
}

void CALLBACK Synth::waveOutProc(HWAVEOUT hwo, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR /*dwParam2*/)
{
	//Global/static callback funtion that waveOut will call
	//dwInstance contains Synth * pointer

	if (uMsg == WOM_DONE)
	{
		Synth* synth = reinterpret_cast<Synth*>(dwInstance);

		if (synth)
		{
			WAVEHDR* hdr = reinterpret_cast<WAVEHDR*>(dwParam1);
			synth->onBufferDone(hdr);
		}
	}
}

void Synth::onBufferDone(WAVEHDR* hdr)
{
	//Called when waveOut finishes with a buffer(WOM_DONE)
	//If still running, refill and resubmit buffer for continuous audio

	if(!m_running.load())
	{
		//If not running, do not requeue
		return;
	}

	//Prepare header memory f necessary(headers prepared already in start())
	//Refill buffer and write again
	fillBuffer(hdr);

	//Resubmit to audio device, on success, audio will continue
	MMRESULT r = waveOutWrite(m_hWaveOut, hdr, sizeof(WAVEHDR));

	(void)r;
}