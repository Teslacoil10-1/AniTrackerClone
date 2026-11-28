import React, { useEffect, useState } from 'react';
import Grid from '../components/Grid';
import Header from '../components/Header';
import './App.css';
import AddModal from '../components/AddModal';
import { api } from './api';
import { useAnimeStore } from './stores/useAnimeStore';

const App = () => {
  const isModal = useAnimeStore((state) => state.isModalOpen);
  const [animes, setAnimes] = useState([]);

  useEffect(() => {
    api
      .get('/fetch')
      .then((res) => {
        setAnimes(res.data.animes ?? []);
      })
      .catch((err) => {
        console.error(err);
      });
  }, []);

  return (
    <div className="content">
      <Header className="theHeader" />
      <Grid animes={animes} />
      {isModal && (
        <AddModal
          onAdded={(newAnime) => setAnimes((prev) => [...prev, newAnime])}
        />
      )}
    </div>
  );
};

export default App;