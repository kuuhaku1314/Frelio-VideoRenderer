/*
 * (C) 2018-2023 see Authors.txt
 *
 * This file is part of MPC-BE.
 *
 * MPC-BE is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * MPC-BE is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "stdafx.h"
#include <InitGuid.h>
#include "VideoRenderer.h"
#include "PropPage.h"

#include "../external/minhook/include/MinHook.h"

template <class T>
static CUnknown* WINAPI CreateInstance(LPUNKNOWN lpunk, HRESULT* phr)
{
	*phr = S_OK;
	CUnknown* punk = new(std::nothrow) T(lpunk, phr);
	if (punk == nullptr) {
		*phr = E_OUTOFMEMORY;
	}
	return punk;
}

const AMOVIESETUP_PIN sudpPins[] = {
	{(LPWSTR)L"Input", FALSE, FALSE, FALSE, FALSE, &CLSID_NULL, nullptr, (UINT)std::size(sudPinTypesIn), sudPinTypesIn},
};

const AMOVIESETUP_FILTER sudFilter[] = {
	{&__uuidof(CMpcVideoRenderer), L"Frelio Video Renderer", MERIT_DO_NOT_USE, (UINT)std::size(sudpPins), sudpPins, CLSID_LegacyAmFilterCategory},
};

CFactoryTemplate g_Templates[] = {
	{sudFilter[0].strName, &__uuidof(CMpcVideoRenderer), CreateInstance<CMpcVideoRenderer>, nullptr, &sudFilter[0]},
	{L"Frelio Video Renderer Settings", &__uuidof(CVRMainPPage), CreateInstance<CVRMainPPage>, nullptr, nullptr},
	{L"Frelio Video Renderer Information", &__uuidof(CVRInfoPPage), CreateInstance<CVRInfoPPage>, nullptr, nullptr}
};

int g_cTemplates = (int)std::size(g_Templates);

// Serialize a repair and a concurrent uninstall. The CLSIDs are private to
// Frelio, but the user may have moved a newer copy to another installation.
static HRESULT UpdateRegistration(bool install)
{
	// BaseClasses uses MAX_PATH buffers. Never silently register a truncated path.
	wchar_t path[MAX_PATH]{};
	const DWORD length = GetModuleFileNameW(g_hInst, path, MAX_PATH);
	if (!length) return HRESULT_FROM_WIN32(GetLastError());
	if (length >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);

	ATL::CHandle mutex(CreateMutexW(nullptr, FALSE, L"Global\\FrelioVideoRenderer.719B1B65.Registration"));
	if (!mutex) return HRESULT_FROM_WIN32(GetLastError());
	const DWORD locked = WaitForSingleObject(mutex, 10000);
	if (locked == WAIT_FAILED) return HRESULT_FROM_WIN32(GetLastError());
	if (locked != WAIT_OBJECT_0 && locked != WAIT_ABANDONED) return HRESULT_FROM_WIN32(ERROR_BUSY);
	struct Unlock {
		HANDLE mutex;
		~Unlock() { ReleaseMutex(mutex); }
	} unlock{mutex};

	if (!install) {
		bool found = false;
		for (const auto& entry : g_Templates) {
			wchar_t guid[40]{}, key[80]{}, owner[MAX_PATH]{};
			if (!StringFromGUID2(*entry.m_ClsID, guid, 40)) return E_FAIL;
			swprintf_s(key, L"CLSID\\%s\\InprocServer32", guid);
			DWORD size = sizeof(owner);
			const auto error = RegGetValueW(HKEY_CLASSES_ROOT, key, nullptr, RRF_RT_REG_SZ, nullptr, owner, &size);
			if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) continue;
			if (error != ERROR_SUCCESS) return HRESULT_FROM_WIN32(error);
			if (CompareStringOrdinal(path, -1, owner, -1, TRUE) != CSTR_EQUAL)
				return HRESULT_FROM_WIN32(ERROR_NOT_OWNER);
			found = true;
		}
		if (!found) return S_OK;
	}
	return AMovieDllRegisterServer2(install);
}

STDAPI DllRegisterServer()
{
	return UpdateRegistration(true);
}

STDAPI DllUnregisterServer()
{
	return UpdateRegistration(false);
}

extern "C" BOOL WINAPI DllEntryPoint(HINSTANCE, ULONG, LPVOID);

BOOL WINAPI DllMain(HINSTANCE hDllHandle, DWORD dwReason, LPVOID pReserved)
{
	switch (dwReason) {
		case DLL_PROCESS_ATTACH:
			MH_Initialize();
			break;
		case DLL_PROCESS_DETACH:
			MH_Uninitialize();
			break;
	}
	return DllEntryPoint(hDllHandle, dwReason, pReserved);
}

void CALLBACK OpenConfiguration(HWND hwnd, HINSTANCE hinst, LPSTR lpszCmdLine, int nCmdShow)
{
	HRESULT hr = S_OK;
	CUnknown *pInstance = CreateInstance<CMpcVideoRenderer>(nullptr, &hr);
	IBaseFilter *pFilter = nullptr;
	pInstance->NonDelegatingQueryInterface(IID_IBaseFilter, (void **)&pFilter);
	if (pFilter) {
		pFilter->AddRef();

		hr = CoInitialize(nullptr);

		// Get PropertyPages interface
		ISpecifyPropertyPages *pProp = nullptr;
		hr = pFilter->QueryInterface<ISpecifyPropertyPages>(&pProp);
		if (SUCCEEDED(hr) && pProp)
		{
			// Get the filter's name and IUnknown pointer.
			FILTER_INFO FilterInfo;
			hr = pFilter->QueryFilterInfo(&FilterInfo);
			// We don't need the graph, so don't sit on a ref to it
			if (FilterInfo.pGraph)
				FilterInfo.pGraph->Release();

			IUnknown *pFilterUnk = nullptr;
			pFilter->QueryInterface<IUnknown>(&pFilterUnk);

			// Show the page.
			CAUUID caGUID;
			pProp->GetPages(&caGUID);
			pProp->Release();
			hr = OleCreatePropertyFrame(
				nullptr,            // Parent window
				0, 0,               // Reserved
				FilterInfo.achName, // Caption for the dialog box
				1,                  // Number of objects (just the filter)
				&pFilterUnk,        // Array of object pointers.
				caGUID.cElems,      // Number of property pages
				caGUID.pElems,      // Array of property page CLSIDs
				0,                  // Locale identifier
				0, nullptr          // Reserved
			);

			// Clean up.
			pFilterUnk->Release();
			CoTaskMemFree(caGUID.pElems);

			hr = S_OK;
		}
		CoUninitialize();
	}
	delete pInstance;
}
