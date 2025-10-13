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
#include <set>
#include <cmath>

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
		{0x5A, 0}, //Z 
		{0x53, 1}, //S
		{0x58, 2}, //X
		{0x44, 3}, //D 
		{0x43, 4}, //C
		{0x56, 5}, //V
		{0x47, 6}, //G
		{0x42, 7}, //B
		{0x48, 8}, //H
		{0x4E, 9}, //N
		{0x4A, 10}, //J
		{0x4D, 11} //M
	};

	std::set<int> pressedKeys;

	try //Try creating and running synth
	{
		Synth synth(44100, 50, 16); //44.1 kHz at 50ms buffer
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


		while (!(GetAsyncKeyState(VK_ESCAPE) & 0x8000)) //Loop to check if key pressed
		{
			for (auto&  kv : keyMap) //
			{
				int vk = kv.first;
				int semitone = kv.second;
				bool down = GetAsyncKeyState(vk) & 0x8000;

				if (down && pressedKeys.find(vk) == pressedKeys.end()) //Change frequency of synth to whatever key is pressed
				{
					synth.noteOn(semitoneToFreq(semitone));
					pressedKeys.insert(vk);
				}
				else if(!down && pressedKeys.find(vk) != pressedKeys.end())
				{
					synth.noteOff(semitoneToFreq(semitone));
					pressedKeys.erase(vk);
				}
			}

			Sleep(1); //Check every millisecond
		}
		synth.allNotesOff();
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