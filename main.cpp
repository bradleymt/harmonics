/*
Simple synthesizer that funtions through threading and use of winmm library to generate audio

To do:
Implement different waveforms
Create functions and headers for harmonics to implement fourier series waveforms
Add MIDI support
*/

#include "synth.h"
#include <iostream>
#include <thread>
#include<chrono>
#include <conio.h>
#include <unordered_map>

double semitoneToFreq(int semitoneOffset) //Function to find frequency of note pressed
{
	//Base note = C4
	int baseMidi = 60;
	int midiNote = baseMidi + semitoneOffset;
	return 440.0 * pow(2.0, (midiNote - 69) / 12.0);
}

int main()
{
	std::cout << "Keyboard Synth Using Keys Z-M. Press escape to disable\n";
	//Map keyboard keys to integers
	std::unordered_map<char, int> keyMap =
	{
		{'Z', 0},  {'S', 1}, {'X', 2}, {'D', 3}, {'C', 4}, {'V', 5}, {'G', 6}, {'B', 7}, {'H', 8}, {'N', 9}, {'J', 10}, {'M', 11}
	};

	try //Try creating and running synth
	{
		Synth synth(44100, 50); //44.1 kHz at 50ms buffer
		MMRESULT r = synth.open();
		if (r != MMSYSERR_NOERROR)
		{
			std::cerr << "Failed to open waveOut devie. MMRESULT =" << r << "\n";
			return 1;;
		}

		r = synth.start();
		if (r != MMSYSERR_NOERROR)
		{
			std::cerr << "Failed to start audio. MMRESULT =" << r << "\n";
			return 1;
		}
		
		int currentFreq = 0;

		while (1) //Loop to check if key pressed
		{
			if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) //Press escape to stop
			{
				break;
			}

			bool keyPressed = false; //Bool for checking if a key is being pressed
			double freq = 0.0;

			for (auto& pair : keyMap) //
			{
				int vk = pair.first;

				if (GetAsyncKeyState(vk) & 0x8000) //Change frequency of synth to whatever key is pressed
				{
					freq = semitoneToFreq(pair.second);
					keyPressed = true;
					break;
				}
			}

			if (keyPressed)
			{
				synth.setFrequency(freq);
				synth.setAmplitude(0.15);
			}
			else
			{
				synth.setAmplitude(0.0);
			}

			Sleep(5); //Check every millisecond
		}

		synth.stop();
		synth.close();

		std::cout << "Stopped" << std::endl;
	}

	catch (const std::exception& e)
	{
		std::cerr << "Exception: " << e.what() << "\n";
	}

	return 0;
}