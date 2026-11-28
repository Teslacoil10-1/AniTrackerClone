import { create } from 'zustand'


export const useAnimeStore = create((set) => ({
  isModalOpen: false,
  toggleModal: () =>
    set((state) => ({
      isModalOpen: !state.isModalOpen,
    })),
}));