//Implementation file for synth header file
#include "synth.h"
#include <cmath>
#include <cstring>
#include <stdexcept>

//constants
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

Synth::Synth(uint32_t sampleRate, uint32_t bufferMs)
	: m_sampleRate(sampleRate),
	m_bufferMs(bufferMs),
	m_bytesPerSample(2), //16 bit mono uses 2 bytes/sample
	m_hWaveOut(nullptr),
	m_running(false),
	m_frequencyHz(440.0), //Default 4th octave A
	m_amplitude(0.0),
	m_phase(0.0)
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

	recomputePhaseInc();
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

	WAVEFORMATEX wfx;
	std::memset(&wfx, 0, sizeof(WAVEFORMATEX));
	wfx.wFormatTag = WAVE_FORMAT_PCM; //PCM format
	wfx.nChannels = 1; //For mono audio
	wfx.nSamplesPerSec = static_cast<DWORD>(m_sampleRate);
	wfx.wBitsPerSample = 16; //For 16 bit audio
	wfx.nBlockAlign = (wfx.wBitsPerSample / 8) * wfx.nChannels;
	wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
	wfx.cbSize = 0;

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

void Synth::setFrequency(double freqHz)
{
	m_frequencyHz.store(freqHz);
	recomputePhaseInc();
}

void Synth::setAmplitude(double amp)
{
	if (amp < 0.0)
	{
		amp = 0.0;
	}

	if (amp > 1.0)
	{
		amp = 1.0;
	}

	m_amplitude.store(amp);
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
	recomputePhaseInc();
}

bool Synth::isRunning() const
{
	return m_running.load();
}

void Synth::recomputePhaseInc()
{
	//Phase incremment per sample for sine wave = 2*pi*f /sampleRate
	double sampleRateLocal = static_cast<double>(m_sampleRate);
	double freq = m_frequencyHz.load();
	m_phaseInc = (2.0 * M_PI * freq) / sampleRateLocal;
}

void Synth::fillBuffer(WAVEHDR* hdr)
{
	//Function to fill WAVEHDR buffer with 16 bit signed PCM samples from oscillator, assuming mono w/ 16 bit samples

	//# of samples to write
	uint32_t samples = m_bufferSamples;
	int16_t* out = reinterpret_cast<int16_t*>(hdr->lpData);

	double amplitude = m_amplitude.load(); //0.0 to 1.0
	double phase = m_phase; //local copy
	double phaseIncLocal = m_phaseInc; //local copy

	//Scale amplitude to 16 bit signed range
	double maxVal = 32767.0 * amplitude;

	for (uint32_t i = 0; i < samples; ++i)
	{
		double s = 2.0 * (phase / (2.0 * M_PI)) - 1.0; //Waveform definition: sawtooth
		double scaled = s * maxVal;
		//Set within int16 range
		if (scaled > 32767.0)
		{
			scaled = 32767.0;
		}
		if (scaled < -32767.0)
		{
			scaled = -32767.0;
		}

		out[i] = static_cast<int16_t>(scaled);

		phase += phaseIncLocal;
		if (phase >= 2.0 * M_PI)
		{
			phase -= 2.0 * M_PI;
		}
	}

	//Store the updated phase back to object state
	m_phase = phase;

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