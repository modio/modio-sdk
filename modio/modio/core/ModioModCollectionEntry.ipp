/*
 *  Copyright (C) 2021 mod.io Pty Ltd. <https://mod.io>
 *
 *  This file is part of the mod.io SDK.
 *
 *  Distributed under the MIT License. (See accompanying file LICENSE or
 *   view online at <https://github.com/modio/modio-sdk/blob/main/LICENSE>)
 *
 */

#ifdef MODIO_SEPARATE_COMPILATION
	#include "modio/core/ModioModCollectionEntry.h"
#endif

#include "modio/core/entities/ModioModInfoList.h"
#include "modio/detail/ModioConstants.h"
#include "modio/core/ModioErrorCode.h"
#include "modio/core/ModioLogger.h"

namespace Modio
{
	MODIOSDK_API ModCollectionEntry::ModCollectionEntry(ModInfo ProfileData, std::string CalculatedModPath)
		: ID(ProfileData.ModId),
		  CurrentState(Modio::ModState::InstallationPending),
		  ModProfile(ProfileData),
		  LocalUserSubscriptions(),
		  PathOnDisk(CalculatedModPath),
		  RetriesRemainingThisSession(Modio::Detail::Constants::Configuration::DefaultNumberOfRetries)
	{}

	MODIOSDK_API ModCollectionEntry::ModCollectionEntry(const ModCollectionEntry& Other)
		: ID(Other.ID),
		  CurrentState(Other.CurrentState.load()),
		  ModProfile(Other.ModProfile),
		  LocalUserSubscriptionCount(Other.LocalUserSubscriptionCount.load()),
		  LocalUserSubscriptions(Other.LocalUserSubscriptions),
		  PathOnDisk(Other.PathOnDisk),
		  SizeOnDisk(Other.SizeOnDisk),
		  LastErrorCode(Other.LastErrorCode),
		  RetriesRemainingThisSession(Modio::Detail::Constants::Configuration::DefaultNumberOfRetries)
	{}

	MODIOSDK_API std::uint8_t ModCollectionEntry::GetRetriesRemaining()
	{
		return RetriesRemainingThisSession;
	}

	MODIOSDK_API void ModCollectionEntry::UpdateModProfile(Modio::ModInfo ProfileData)
	{
		// check version in metadata and set pending install if need be
		if (ModProfile.FileInfo.has_value() && ProfileData.FileInfo.has_value())
		{
			if (ModProfile.FileInfo.value().MetadataId != ProfileData.FileInfo.value().MetadataId)
			{
				SetModState(Modio::ModState::UpdatePending);
			}
		}
		ModProfile = ProfileData;
	}

	MODIOSDK_API std::uint8_t ModCollectionEntry::AddLocalUserSubscription(Modio::Optional<Modio::User> User)
	{
		if (User.has_value())
		{
			// if the mod's CurrentState is UninstallPending, it would be preferable to switch state back to Installed.
			// However, we don't yet have a way to verify the modfiles pending uninstall to check that they are intact
			// and up to date.
			//
			// For now, until we have a mod manifest available, we will allow the mod to uninstall so that we can be
			// confident the files are valid on reinstall.

			LocalUserSubscriptions.insert(User->UserId);
		}
		return std::uint8_t(LocalUserSubscriptions.size());
	}

	MODIOSDK_API std::uint8_t ModCollectionEntry::RemoveLocalUserSubscription(Modio::Optional<Modio::User> User)
	{
		if (User.has_value())
		{
			LocalUserSubscriptions.erase(User->UserId);
			if (LocalUserSubscriptions.size() == 0)
			{
				SetModState(ModState::UninstallPending);
				Modio::Detail::Logger().Log(Modio::LogLevel::Info, Modio::LogCategory::ModManagement,
											"Reference count for mod {} now 0, marking for uninstallation", ID);
			}
		}
		return std::uint8_t(LocalUserSubscriptions.size());
	}

	MODIOSDK_API void ModCollectionEntry::SetModState(Modio::ModState NewState)
	{
		Modio::Detail::Logger().Log(LogLevel::Trace, LogCategory::ModManagement, "Setting mod {} state from {} to {}", GetID(),
									Modio::ModStateToString(CurrentState), Modio::ModStateToString(NewState));
		
		if (NewState == Modio::ModState::Installed)
		{
			RetriesRemainingThisSession = Modio::Detail::Constants::Configuration::DefaultNumberOfRetries;
		}

		// If we transition to pending uninstall from any other state, clear the retry state left by earlier
		// installation or update attempts so that we will attempt to uninstall. The never retry reason only describes
		// why installation is not possible, so it must not prevent the mod from being removed.
		if (CurrentState != ModState::UninstallPending && NewState == ModState::UninstallPending)
		{
			ClearModNoRetry();
			LastErrorCode = {};
			NeverRetryReason = {};
			RetriesRemainingThisSession = Modio::Detail::Constants::Configuration::DefaultNumberOfRetries;
		}

		CurrentState.store(NewState);
	}

	MODIOSDK_API Modio::ErrorCode ModCollectionEntry::GetLastError() const
	{
		return LastErrorCode;
	}

	MODIOSDK_API void ModCollectionEntry::MarkModNoRetryThisSession()
	{
		ShouldNotRetry.store(true);
	}

	MODIOSDK_API void ModCollectionEntry::SetLastError(Modio::ErrorCode Reason)
	{
		// For uninstallations, defer immediately if the error indicates we should defer, else make a number of retry
		// attempts then stop
		if (GetModState() == ModState::UninstallPending)
		{
			if (Modio::ErrorCodeMatches(Reason, Modio::ErrorConditionTypes::ModDeleteDeferredError))
			{
				MarkModNoRetryThisSession();
				return;
			}
			else
			{
				if (RetriesRemainingThisSession > 0)
				{
					RetriesRemainingThisSession--;
				}
				if (RetriesRemainingThisSession == 0)
				{
					MarkModNoRetryThisSession();
				}
			}
		}
		// For installations, if we should retry, make a fixed number of attempts then stop.
		// If the error is unrecoverable, prevent future reattempts permanently.
		// Otherwise, defer to next startup
		else
		{
			if (Modio::ErrorCodeMatches(Reason, Modio::ErrorConditionTypes::ModInstallRetryableError))
			{
				if (RetriesRemainingThisSession > 0)
				{
					RetriesRemainingThisSession--;
				}
				if (RetriesRemainingThisSession == 0)
				{
					MarkModNoRetryThisSession();
				}
			}
			else if (Modio::ErrorCodeMatches(Reason, Modio::ErrorConditionTypes::ModInstallUnrecoverableError))
			{
				NeverRetryReason = Reason;
			}
			else
			{
				MarkModNoRetryThisSession();
			}
		}

		LastErrorCode = Reason;
	}

	MODIOSDK_API void ModCollectionEntry::ClearModNoRetry()
	{
		ShouldNotRetry.store(false);
	}

	MODIOSDK_API bool ModCollectionEntry::ShouldRetry()
	{
		// Should only retry if we have don't have a never retry reason AND ShouldNotRetry is not set
		return !NeverRetryReason && !ShouldNotRetry.load();
	}

	MODIOSDK_API Modio::ModState ModCollectionEntry::GetModState() const
	{
		return CurrentState.load();
	}

	MODIOSDK_API Modio::ModID ModCollectionEntry::GetID() const
	{
		return ID;
	}

	MODIOSDK_API const Modio::ModInfo& ModCollectionEntry::GetModProfile() const
	{
		return ModProfile;
	}

	MODIOSDK_API std::string ModCollectionEntry::GetPath() const
	{
		return PathOnDisk;
	}

	MODIOSDK_API Modio::Optional<Modio::FileSize> ModCollectionEntry::GetSizeOnDisk() const
	{
		if (CurrentState == ModState::Installed)
		{
			return SizeOnDisk;
		}
		else
		{
			return {};
		}
	}

	MODIOSDK_API Modio::FileSize ModCollectionEntry::GetRawSizeOnDisk() const
	{
		return SizeOnDisk;
	}

	MODIOSDK_API std::set<Modio::UserID> ModCollectionEntry::GetLocalUserSubscriptions() const
	{
		return LocalUserSubscriptions;
	}

	MODIOSDK_API Modio::ErrorCode ModCollectionEntry::GetNeverRetryReason() const
	{
		return NeverRetryReason;
	}

	MODIOSDK_API void ModCollectionEntry::UpdateSizeOnDisk(Modio::FileSize NewSize)
	{
		SizeOnDisk = NewSize;
	}

	MODIOSDK_API void ModCollectionEntry::UpdateModPath(std::string NewPath)
	{
		PathOnDisk = NewPath;
	}

	void RollbackTransactionImpl(Modio::ModCollectionEntry& Entry)
	{
		if (!Entry.RollbackState.has_value())
		{
			Modio::Detail::Logger().Log(Modio::LogLevel::Warning, Modio::LogCategory::ModManagement,
										"Tried to rollback a transaction on a mod in the system collection while no "
										"transaction was occurring!");
			return;
		}
		else
		{
			Entry.CurrentState.store(Entry.RollbackState.take().value());
		}
	}

	void BeginTransactionImpl(Modio::ModCollectionEntry& Entry)
	{
		if (Entry.CurrentState == Modio::ModState::Downloading || Entry.CurrentState == Modio::ModState::Extracting ||
			Entry.RollbackState.has_value())
		{
			Modio::Detail::Logger().Log(
				Modio::LogLevel::Warning, Modio::LogCategory::ModManagement,
				"Beginning transaction on a mod in the system collection while a transaction is "
				"already occurring!");
			return;
		}
		else
		{
			Entry.RollbackState = Entry.CurrentState.load();
		}
	}

	MODIOSDK_API Modio::ModCollectionEntry& ModCollectionEntry::operator=(const Modio::ModCollectionEntry& Other)
	{
		ID = Other.ID;
		CurrentState.store(Other.CurrentState.load());
		ModProfile = Other.ModProfile;
		LocalUserSubscriptions = Other.LocalUserSubscriptions;
		LocalUserSubscriptionCount.store(Other.LocalUserSubscriptionCount.load());
		PathOnDisk = Other.PathOnDisk;
		SizeOnDisk = Other.SizeOnDisk;
		RetriesRemainingThisSession = Other.RetriesRemainingThisSession;
		LastErrorCode = Other.LastErrorCode;
		return *this;
	}

	void SetState(Modio::ModProgressInfo& Info, Modio::ModProgressInfo::EModProgressState State)
	{
		Info.CurrentState = State;
	}

	void SetCurrentProgress(Modio::ModProgressInfo& Info, Modio::FileSize NewValue)
	{
		switch (Info.CurrentState)
		{
			case Modio::ModProgressInfo::EModProgressState::Initializing:
				return;
			case Modio::ModProgressInfo::EModProgressState::Downloading:
				Info.DownloadCurrent = NewValue;
				return;
			case Modio::ModProgressInfo::EModProgressState::Extracting:
				Info.ExtractCurrent = NewValue;
				return;
			case Modio::ModProgressInfo::EModProgressState::Uploading:
				Info.UploadCurrent = NewValue;
				return;
			case Modio::ModProgressInfo::EModProgressState::Compressing:
				Info.CompressCurrent = NewValue;
				MODIO_FALL_THROUGH;
			default:
				return;
		}
	}

	void IncrementCurrentProgress(Modio::ModProgressInfo& Info, Modio::FileSize NewValue)
	{
		switch (Info.CurrentState)
		{
			case Modio::ModProgressInfo::EModProgressState::Initializing:
				return;
			case Modio::ModProgressInfo::EModProgressState::Downloading:
				Info.DownloadCurrent += NewValue;
				return;
			case Modio::ModProgressInfo::EModProgressState::Extracting:
				Info.ExtractCurrent += NewValue;
				return;
			case Modio::ModProgressInfo::EModProgressState::Uploading:
				Info.UploadCurrent += NewValue;
				return;
			case Modio::ModProgressInfo::EModProgressState::Compressing:
				Info.CompressCurrent += NewValue;
				MODIO_FALL_THROUGH;
			default:
				return;
		}
	}

	void CompleteProgressState(Modio::ModProgressInfo& Info, Modio::ModProgressInfo::EModProgressState State)
	{
		switch (State)
		{
			case Modio::ModProgressInfo::EModProgressState::Initializing:
				return;
			case Modio::ModProgressInfo::EModProgressState::Downloading:
				Info.DownloadCurrent = Info.DownloadTotal;
				return;
			case Modio::ModProgressInfo::EModProgressState::Extracting:
				Info.ExtractCurrent = Info.ExtractTotal;
				return;
			case Modio::ModProgressInfo::EModProgressState::Compressing:
				Info.CompressCurrent = Info.CompressTotal;
				return;
			case Modio::ModProgressInfo::EModProgressState::Uploading:
				Info.UploadCurrent = Info.UploadTotal;
				return;
			default:
				return;
		}
	}

	void SetTotalProgress(Modio::ModProgressInfo& Info, Modio::ModProgressInfo::EModProgressState State,
						  Modio::FileSize NewTotal)
	{
		switch (State)
		{
			case Modio::ModProgressInfo::EModProgressState::Initializing:
				return;
			case Modio::ModProgressInfo::EModProgressState::Downloading:
				Info.DownloadTotal = NewTotal;
				return;
			case Modio::ModProgressInfo::EModProgressState::Extracting:
				Info.ExtractTotal = NewTotal;
				return;
			case Modio::ModProgressInfo::EModProgressState::Uploading:
				Info.UploadTotal = NewTotal;
				return;
			case Modio::ModProgressInfo::EModProgressState::Compressing:
				Info.CompressTotal = NewTotal;
				MODIO_FALL_THROUGH;
			default:
				return;
		}
	}

	BaseModList::BaseModList(std::vector<Modio::ModID>&& NewIDs)
		: InternalList(std::make_move_iterator(NewIDs.begin()), std::make_move_iterator(NewIDs.end()))
	{}

	BaseModList::BaseModList(std::vector<Modio::ModID> NewIDs) : InternalList(NewIDs.begin(), NewIDs.end()) {}

	BaseModList::BaseModList() {}

	bool BaseModList::AddMod(Modio::ModInfo Mod)
	{
		return InternalList.insert(Mod.ModId).second;
	}

	void BaseModList::RemoveMod(Modio::ModID Mod)
	{
		InternalList.erase(Mod);
	}

	const std::set<Modio::ModID>& BaseModList::Get() const
	{
		return InternalList;
	}

	std::set<Modio::ModID>& BaseModList::Get() 
	{
		return InternalList;
	}

	MODIOSDK_API std::map<Modio::ModID, Modio::UserSubscriptionList::ChangeType> UserSubscriptionList::CalculateChanges(
		const Modio::UserSubscriptionList& Original, const Modio::UserSubscriptionList& Updated)
	{
		std::map<Modio::ModID, Modio::UserSubscriptionListChangeType> Diff;

		std::vector<Modio::ModID> ChangedMods;
		// Get a vector of all ModIDs that only occur in either Original or Updated but not both
		std::set_symmetric_difference(Original.InternalList.begin(), Original.InternalList.end(),
									  Updated.InternalList.begin(), Updated.InternalList.end(),
									  std::back_inserter(ChangedMods));
		// For each Mod ID that was present only in one set...
		for (Modio::ModID ChangedModID : ChangedMods)
		{
			// If the Mod ID not present in the original set, it must be an addition
			if (Original.InternalList.find(ChangedModID) == Original.InternalList.end())
			{
				Diff[ChangedModID] = Modio::UserSubscriptionListChangeType::Added;
			}
			else
			{
				// if the mod ID was present in the original set, it must NOT be in the new set. Therefore it is a
				// removal.
				Diff[ChangedModID] = Modio::UserSubscriptionListChangeType::Removed;
			}
		}

		return Diff;
	}

	MODIOSDK_API std::map<Modio::ModID, Modio::UserSubscriptionList::ChangeType> UserSubscriptionList::CalculateUpdates(
		const Modio::ModInfoList& Baseline, const Modio::ModCollection& Collection)
	{
		std::map<Modio ::ModID, ChangeType> Diff;

		for (const Modio::ModInfo& Profile : Baseline)
		{
			if (Modio::Optional<Modio::ModCollectionEntry&> FoundEntry = Collection.GetByModID(Profile.ModId))
			{
				const Modio::ModInfo& LocalInfo = FoundEntry->GetModProfile();

				// If one or the other doesnt have a file info, continue
				if (!LocalInfo.FileInfo || !Profile.FileInfo)
				{
					continue;
				}

				// Check the file metadata IDs
				if (LocalInfo.FileInfo->MetadataId != Profile.FileInfo->MetadataId)
				{
					Diff[Profile.ModId] = Modio::UserSubscriptionList::ChangeType::Updated;
				}
			}
		}

		return Diff;
	}

	MODIOSDK_API ModCollection::ModCollection(
		std::map<Modio::ModID, std::shared_ptr<Modio::ModCollectionEntry>> Entries)
	{
		for (auto& ModEntry : Entries)
		{
			ModEntries.emplace(
				std::make_pair(ModEntry.first, std::make_shared<Modio::ModCollectionEntry>(*ModEntry.second)));
		}
	}
	MODIOSDK_API const Modio::ModCollection ModCollection::FilterByUserSubscriptions(
		const UserSubscriptionList& UserSubscriptions) const
	{
		Modio::ModCollection FilteredCollection;
		for (Modio::ModID UserModID : UserSubscriptions.Get())
		{
			if (ModEntries.count(UserModID))
			{
				FilteredCollection.ModEntries[UserModID] = ModEntries.at(UserModID);
			}
			else
			{
				// Silently fail for now, don't spam the log - empty list should only occur before first
				// FetchExternalUpdatesAsync
				/*Modio::Detail::Logger().Log(Modio::LogLevel::Warning, Modio::LogCategory::ModManagement,
									"Trying to look up mod ID {} but it is not present in local metadata",
									UserModID);*/
			}
		}
		return FilteredCollection;
	}

	MODIOSDK_API bool ModCollection::AddOrUpdateMod(Modio::ModInfo ModToAdd, std::string CalculatedModPath)
	{
		if (ModEntries.find(ModToAdd.ModId) == ModEntries.end())
		{
			ModEntries[ModToAdd.ModId] = std::make_shared<Modio::ModCollectionEntry>(ModToAdd, CalculatedModPath);
			return true;
		}
		else
		{
			ModEntries[ModToAdd.ModId]->UpdateModProfile(ModToAdd);
			return false;
		}
	}

	MODIOSDK_API bool ModCollection::UpdateMod(Modio::ModInfo ModToUpdate, std::string CalculatedModPath)
	{
		auto ModEntry = ModEntries.find(ModToUpdate.ModId);
		if (ModEntry == ModEntries.end())
		{
			return false;
		}
		else
		{
			(ModEntry)->second->UpdateModProfile(ModToUpdate);
			(ModEntry)->second->UpdateModPath(CalculatedModPath);
			return true;
		}
	}

	MODIOSDK_API bool ModCollection::UpdateModPath(Modio::ModID ModToUpdate, std::string CalculatedModPath)
	{
		auto ModEntry = ModEntries.find(ModToUpdate);
		if (ModEntry == ModEntries.end())
		{
			return false;
		}
		else
		{
			(ModEntry)->second->UpdateModPath(CalculatedModPath);
			return true;
		}
	}

	MODIOSDK_API const std::map<Modio::ModID, std::shared_ptr<Modio::ModCollectionEntry>>& ModCollection::Entries()
		const
	{
		return ModEntries;
	}

	MODIOSDK_API std::map<Modio::ModID, std::shared_ptr<Modio::ModCollectionEntry>>& ModCollection::Entries()
	{
		return ModEntries;
	}

	MODIOSDK_API Modio::Optional<Modio::ModCollectionEntry&> ModCollection::GetByModID(Modio::ModID ModId) const
	{
		if (ModEntries.count(ModId))
		{
			return *(ModEntries.at(ModId));
		}
		else
		{
			return {};
		}
	}

	MODIOSDK_API bool ModCollection::RemoveMod(Modio::ModID ModId, bool bForce)
	{
		if (ModEntries.count(ModId))
		{
			if ((ModEntries.at(ModId)->GetModState() == ModState::UninstallPending) || (bForce == true))
			{
				ModEntries.erase(ModId);
				return true;
			}
			else
			{
				Modio::Detail::Logger().Log(
					Modio::LogLevel::Warning, Modio::LogCategory::ModManagement,
					"Failed to remove Mod {} from Mod Collection as its state is not UninstallPending", ModId);
			}
		}
		return false;
	}

	MODIOSDK_API std::vector<std::shared_ptr<Modio::ModCollectionEntry>> ModCollection::SortEntriesByRetryPriority()
		const
	{
		std::vector<std::shared_ptr<Modio::ModCollectionEntry>> SortedEntries;
		// Copy the entries to the vector
		for (const std::pair<const Modio::ModID, std::shared_ptr<Modio::ModCollectionEntry>>& Elem : ModEntries)
		{
			SortedEntries.push_back(Elem.second);
		}
		// Sort the entries by priority (that is, entries which can be retried should be first, and entries which
		// haven't been retried this session should be higher )
		auto FirstElemWithNoRetry =
			std::partition(SortedEntries.begin(), SortedEntries.end(),
						   [](std::shared_ptr<Modio::ModCollectionEntry> Elem) { return Elem->ShouldRetry(); });
		std::partition(
			SortedEntries.begin(), FirstElemWithNoRetry, [](std::shared_ptr<Modio::ModCollectionEntry> Elem) {
				return Elem->GetRetriesRemaining() == Modio::Detail::Constants::Configuration::DefaultNumberOfRetries;
			});
		return SortedEntries;
	}

	MODIOSDK_API void ModEventLog::AddEntry(Modio::ModManagementEvent Entry)
	{
		Modio::Detail::Logger().Log(Modio::LogLevel::Info, Modio::LogCategory::ModManagement,
									"Adding ModManagementEvent {} with status {} to ModEventLog for ModID {}",
									Modio::ModManagementEvent::ModManagementEventToString(Entry.Event),
									Entry.Status.value(),
									Entry.ID);
		//									static_cast<std::uint8_t>(Entry.Event), Entry.Status.value(), Entry.ID);
		InternalData.push_back(std::move(Entry));
	}

} // namespace Modio
